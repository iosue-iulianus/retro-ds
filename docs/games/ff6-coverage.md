# Final Fantasy VI: what was checked, case by case

An audit of FF6-2 and FF6-3 (the battle pages and touch) against the game's battle code in the disassembly (`everything8215/ff6`, `src/btlgfx/cursor.asm` and `menu.asm`: the menu's states and what each does with the pad), made Dec 7 to 8, 2026 on the host. Rules are in `final-fantasy-vi.md`; this page says, for each case, what the game does, what RetroDS does, and how sure that is.

Verdicts: **right** (checked against the game in the harness, the check named), **fixed** (was wrong, fixed in this pass, the check named), **stopgap** (the game's own picture moved over: works, not drawn by RetroDS), **not covered** (RetroDS does nothing for it; what happens instead), **untested** (should work by how it's built, nobody has run it), **question** (for the owner).

Everything here is **host** unless it says device. On the **device** (the Duo, build 1.2.0-ff6, Dec 8, 2026, by adb while the owner slept: screenshots of both screens and taps on the bottom one) three things were tried: the commands page and party list with a tap on Fight and on an enemy through to the next character's turn; Whelk's dialogue showing uncovered on the game screen; Row tapped with the Short command set. All as on the host. Cost there: 60 fps held, emulating 7.1 to 7.4 ms a frame, drawing 2.2 to 2.6 ms, the bottom screen redrawn 90 of 300 frames at 0.86 ms each. The owner hasn't tried it yet (`ff6-duo-checklist.md`).

## How it's checked

| Check (`scripts/check-games.sh --ff6 ROM`) | What it does |
|---|---|
| `ff6states` | the page against the game's menu queue, every frame, through ten flows (1260 frames) |
| `ff6taps` | twelve taps as the app makes them, against the action the game queued |
| `ff6cases` | the 35 staged battles of `tools/ff6_cases.py` (a row each: a party made by `tools/ff6_save.py`, loaded through Continue, a formation started): steps, then what the page as text and the game must show |
| `ff6soak` | ten battles (front, back, pincer, side, six targets, three bosses) played by seeded random taps and pad presses, every frame checked, with the address and undefined-behaviour sanitizers |
| `ff6fresh` | power-on with no state and no save, through New Game to Narshe's first battle, then soaked |
| `ff6pad`, `ff6menus`, `ff6acts`, `ff6party` | (from November) the pad moves the hand as drawn; each command's menu and list; taps that act; the party screen pixel for pixel |

The contact sheet (`tools/ff6_cases.py sheet ROM out.png`) shows the game's picture beside the page for every case.

## The game's menu states, and what the page does in each

The battle menu is a queue of states at `$7BC2` (`MENU_INPUT`, 00 to 41). All 66 are accounted for (`ff6_menu_shown`):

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
| 3B, 3C, 3E | the battle dialogue window (every menu closed) | the party page; the game screen uncovered | fixed (below) |
| 00, 03, 11 | none; unused | (no menu) | right |

## Found and fixed in this pass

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

## Commands

| Case | The game | RetroDS | Verdict | Shown by |
|---|---|---|---|---|
| Fight | target, an enemy first | target page, tap an enemy | right | `ff6acts`, case header |
| Item | the Item list; curative items open the status window, then a target | list (one column, how many), target | right | cases zombie-wound, items-full, items-empty |
| Magic | the Magic list (two columns, gaps for spells not known), MP | list, greyed with too little MP | right | cases mp-short, summon; `ff6acts` |
| the esper (Summon) | Up from the Magic list's top row | its own line above the spells; tap it | right | case summon, `ff6taps` |
| X-Magic | the Magic list twice, no esper | list, target, list, target | right | case xmagic |
| Morph, Revert | target select on Terra herself, A | target page, the hand on Terra; only her button does anything | right | case morph |
| Steal, Capture, Sketch, Control, Jump, Runic, Mimic, GP Rain, Health, Shock, Possess | straight to target select | target page with the command's name | right for Steal, Control, Jump, Runic (label only), Mimic (label), Shock (label, the Leo state); **untested**: Capture, GP Rain, Health, Possess, Leap | cases steal-runic, sketch-control, jump, gogo |
| SwdTech | a bar that fills; A at a level | eight buttons and the bar; a tap waits for the bar | right | case swdtech |
| Blitz | the pad enters a code, A | buttons with the codes; a tap presses the code; a wrong code on the pad does nothing | right | case blitz-wrong, `ff6acts` |
| Tools, Throw | lists of what's carried | list | right | cases tools, throw |
| Lore | 24, one column, MP | list | right | case lore-all |
| Rage | up to 255, two columns | list, 51 pages | right | case rage-all |
| Dance | 8, two columns | list | right | case dance |
| Magitek | Terra's eight, the others' four (gaps) | list | right | case magitek, `ff6fresh` |
| Slot | the reels | the game's own, a tap is A | stopgap | case slot |
| Row, Def. | Left / Right (L / R held, Short set) | buttons either side of the commands | fixed | `ff6taps`, case commands-short |
| Gogo's commands | whatever the Status screen gave; SwdTech grey without a sword | as the game's list | right | case gogo |
| A command the game greys (Imp; no MP...) | the cursor skips it | grey, a tap does nothing | right | case imp, `ff6taps` |
| Relm controlling a monster | the monster's attacks in the command window | its attacks as the commands, no Row or Def. | **untested** (needs a Control that takes) | |
| Gau's Leap | only on the Veldt | the command shows when the game lists it | **untested** | |

## Characters the player doesn't control

| Case | The game | RetroDS | Verdict | Shown by |
|---|---|---|---|---|
| Umaro | never gets a menu | in the party's list, never yellow, no commands | right | case umaro |
| Berserk, Muddled | act by themselves | no turn | right | case berserk-muddled |
| Stop, Sleep, Petrify | no turn | no turn | right | case stop-sleep-petrify |
| Zombie, Wound | no turn; the dead can be a Fenix Down's target | no turn; the dead character's button works | right | case zombie-wound |
| A character dies (or the battle ends) with their menu open | the game closes the menu | the page stays till the menu is gone; a tap's presses left are dropped | right for the dropping (`ff6taps`); the rest by `ff6soak` | |
| Charm, Condemned, a Dance or Rage in progress, Gau after Rage | no menu (or a counter the game draws over the character) | nothing special: no menu, no turn | **untested** | |
| Colosseum | the fight plays itself | the party page | **untested** | |
| Guests (Banon, Leo, the ghosts, Vicks and Wedge, the moogles) | commands of their own | as any character; portraits by the menu's rule | right for Vicks and Wedge (`ff6fresh`), Leo's Shock (the Leo state); the rest **untested** | |

## Battle types and special battles

| Case | Verdict | Shown by |
|---|---|---|
| Front, back, pincer, side attack | right: the target page lists every enemy, the party both sides; taps act | cases back-attack, pincer, side-attack; `ff6soak` |
| Six enemies | right | `ff6soak` ($88) |
| A battle that starts with dialogue (Whelk, Vargas) | fixed | case dialogue, `ff6soak` |
| Wrexsoul, Kefka's last form, Ultros, TunnelArmr | no failure in a soak; nobody has looked at their special moments | `ff6soak` |
| The Phantom Train, the final battle's party switching between tiers, multi-party battles, an enemy hidden or with no name | **untested** | |
| The start of a battle (about a second) | the logo below, the strip black | right (`ff6fresh`) |

## Lists at their edges

| Case | Verdict | Shown by |
|---|---|---|
| An empty Item list | right: no buttons, the hand on the first line, Back works | case items-empty |
| A full Item list (255 kinds) | right: 51 pages, stops at the end | case items-full |
| Items that can't be used in battle | right: grey | `ff6pad` (Sleeping Bag) |
| Magic with no spell and no esper | right: the game leaves Magic out of the commands | case magic-none |
| Too little MP | right: grey spells, a grey esper, a tap does nothing | case mp-short |
| Every Rage, every Lore, every Dance, Blitz, SwdTech | right | cases rage-all, lore-all, dance, blitz-wrong, swdtech |

## Display

| Case | Verdict | Shown by |
|---|---|---|
| 9999 HP, 999 MP, six-letter names | right: nothing touches (the "4-digit HP runs into the label" of November was fixed then, in 1f66dcb) | case limits |
| Time gauges | right: the same pieces and fill as the game's, compared by eye at 5x on four characters (only the window's shade behind them differs) | case limits' pictures |
| Portraits | fixed (above); all fourteen characters' seen on the sheet | sheet |
| Status icons beside a name | **not covered**: not drawn (the target page names a character's first status in words) | |
| Window style and colours, the font colour | right on the party screen (pixel-exact, `ff6party`); the battle pages read the same bytes; only style 1 was rendered there | |
| Short or Window command set | right | cases commands-short, commands-window |
| Battle speed, Wait or Active, cursor memory | nothing to draw: the page follows the game's cursor wherever the game puts it | `ff6soak` runs Wait mode only: Active **untested** |

## Rev 1 (`C0FA0464`)

**Not attempted in this pass**: the Rev 1 ROM isn't beside the others (only USA 1.0 is in `~/projects/snes-ds`). Everything new reads work RAM and the same ROM tables as before; the one thing that is 1.0 only is the harness's forced battle type (a cheat on bank C2), which the app never uses. To do when the ROM is back: `tools/ff6_cases.py make REV1ROM --data ../test-data/rev1` and `check-games.sh --ff6 REV1ROM --data ../test-data/rev1`.

## Where the page falls back to the game's own picture

Every battle state where RetroDS doesn't draw (the owner's question of Dec 7):

1. **Slot** (Setzer): the reels. A tap anywhere is A.
2. **The weapons in hand** (Up from the Item list's top row): swapping a weapon or shield mid-battle. Pad only.
3. **Battle dialogue**: on the game screen, as in the game (not moved).

Everything else in battle is drawn. Outside battle nothing is, by the owner's decision (FF6-4).

## Questions for the owner

1. **Spreading a spell over everyone.** In the game L or R on the target select puts a spell on all enemies or all allies. The pad still does it; touch can't. A button for it on the target page would be a layout change (a mockup first).
2. **A target that can't be moved** (Morph, Rage, Dance, Runic: the hand is on the character themselves). Only that character's button confirms now; a tap anywhere else does nothing. Should any tap on the target page confirm?
3. **Slot and the weapons in hand** are the game's own picture moved over. Worth drawing (Slot: three reel buttons; the hands: two buttons), or leave?
4. **Kefka and other characters with no portrait** (edited saves only) show no portrait now instead of Terra's. Fine?
5. **The update check** may offer 1.2.0 over this 1.2.0-ff6 test build (same for the Reddit tester's 1.1.1-ff6).
6. **Rev 1**: its ROM isn't beside the others any more; put it in `~` to have its states made and checked.
