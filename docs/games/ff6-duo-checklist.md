# Final Fantasy VI on the Duo: what to try

For someone who doesn't know the game. Ten battles are waiting in the save state slots (Load, Slot 0 to 9); each line says what you should see and what to tap. The game is on the top screen, the battle page on the bottom one. Nothing here needs knowing how to play: if a line doesn't match what happens, that's the bug to report (the slot number and what you saw is enough).

In every battle: the top screen shows the fight, with a list of your four characters under it (name, HP, MP, a bar that fills until it's their turn). The bottom screen shows whose turn it is top left and big buttons to tap. A hand marks where the game's own cursor is; the D-pad and A, B still work as in the game.

Your own Final Fantasy saves on the Duo were backed up before these went on (`test-data/duo-backups/`, the newest folder).

| Slot | What it is | Do this | You should see |
|---|---|---|---|
| 0 | An ordinary turn (Terra) | Tap **Fight**, then one of the two **Brawler** buttons | The top right window says Fight and Brawler; she attacks that enemy. The page stays still for a moment, then shows the next character's buttons (it must not flick back through other pages) |
| 0 | A long list, by touch | Load slot 0 again. Tap **Item**. Hold a finger on the **down arrow** at the bottom | After a moment the pages run on by themselves, about seven a second, and stop at 14/14 (the arrow goes). The up arrow the same. **Back** returns to the commands |
| 0 | A long list, by the D-pad | Tap **Item**. Hold **Down** on the D-pad | The list scrolls smoothly, stays the item list the whole time, and stops on your last item (14/14), as the arrows do. It no longer runs on into the game's empty rows. Up goes back |
| 0 | A healing item | Tap **Item**, tap **Tonic** (or any item in white), then tap one of the four names at the bottom | The names are your characters; the one you tap is healed (a green number on the top screen) |
| 0 | The end of a battle | Beat both enemies (Fight, an enemy, a few times) | The game writes what you won at the top of the top screen and waits. **Tap anywhere on the bottom screen** (or press A): the next line, and the battle ends |
| 1 | The other command layout | Look, then tap **Row** (left edge) | The four commands lie in a cross here, not a list: that is the game's own Short command layout (its Config screen, Cmd.Set), set in this slot to try it; slot 0 has the usual one. Tapping Row: Terra walks to the back (or front) row and her turn ends. No other menu may open |
| 2 | A boss that talks first | Just look, then **tap the bottom screen** (or press A) a few times | "VICKS: Hold it!" is written at the bottom of the top screen. Each tap shows the next box of the speech (about eight); when the talking is over the party list is back and a turn starts. While they talk, the game's own window is what you see there: nothing is drawn over it |
| 3 | Gogo, who can have any commands | Check the window top left says **GOGO** (if it says SABIN a turn has passed: load the slot again). Tap **Blitz**, then tap **Pummel** | Eight moves, each with a code of arrows. The page presses the code for you: he punches. The D-pad doesn't move a cursor on this page: in the game a Blitz is done by entering its code on the D-pad and pressing A, and that still works (the codes are written on the buttons). **SwdTech** is grey and does nothing when tapped (he holds no sword) |
| 4 | Cyan's sword bar | Tap **SwdTech**, then tap the third name (**3 Slash**) | The numbers 1 to 8 over a bar that fills from left to right, again and again; the number the bar has reached is yellow. Eight numbered techniques, and no hand moving over them. Tap once and wait: the hand goes on the one you tapped, its name yellow, and when the bar reaches its number he does the move |
| 5 | A very long list (Gau) | Tap **Rage**. Hold a finger on the **down arrow** (or hold Down on the D-pad) | Monster names, two across, 26 pages. Held, the pages run on to 26/26 and stop. Tap a name, then tap **any** button on the next page (GAU, or an enemy): the hand is on Gau and can't be moved, so any tap confirms. He turns into that monster and fights by himself from then on |
| 6 | Everyone in armour | Tap **MagiTek** | Terra has eight attacks. **Back** is bottom right, away from the list: tap it. Now tap **Def.** (the tall button at the right edge): Terra defends, and the window top left changes from TERRA to **EDGAR**. Tap **MagiTek** again: Edgar's list has four attacks, with empty places where Terra's others are |
| 7 | The slot machine (Setzer) | Tap **Slot**, then tap anywhere on the bottom screen three times, slowly | The game's own three reels appear on the bottom screen (this one isn't redrawn). Each tap stops a reel. With all three stopped the game waits, and the words **Tap or press A** appear in the window beside the reels: tap once more and something happens on the top screen |
| 8 | A dead character | Tap **Item**, **Fenix Down**, then **LOCKE** at the bottom | Locke (0 HP in the list) gets up. Edgar is a zombie and never gets a turn |
| 9 | Your party on both sides of the enemies | Tap **Magic**, tap **Cure** (top left), then tap **SABIN** at the bottom | The four names are all there though the characters stand on two sides; Sabin is healed |
| 9, or 0 | A spell on everyone | Tap **Magic**, **Cure**, then **All** (bottom right, above Back), then any of the four names | All turns yellow and the hand is on all four names (and on all four characters on the top screen); the tap heals everyone. With **Fight** there is no All (an attack is on one enemy) |

## Outside battle, and the rest (Dec 8, second round)

| Where | Do this | You should see |
|---|---|---|
| Your own save, walking | Touch the bottom screen (the party screen) | Nothing happens. RetroDS's menu opens from a touch on the top screen (the game) only |
| Your own save, walking | Press **X**, wait, press **B** | The two screens fade together: the party screen dims as the game fades out, the logo comes up with the game's menu, goes with it, and the party screen comes back with the game. Inside the menu, changing page leaves the logo as it is |
| Any slot | Open RetroDS's menu, **This game**, **Party list on the game screen**: **Off**, go back | The top screen shows the game's own battle windows, nothing over them; the bottom screen's buttons work as before. **On**: the list is back |
| Any slot | RetroDS's menu, **System**, the last row, **Submit a bug report** | **Android's own text box** now, as on the game list: type, or use your keyboard's microphone. **OK** saves the report with your note ("Bug report saved in bug-reports" under the rows); **Cancel** saves it without a note (the moment is already taken) |
| The game list | **START** (Settings), **System**, **Submit a bug report** | Android's text box; OK saves the report of the app, Cancel makes none |
| Any slot, signed in to RetroAchievements | Load a slot | The RetroAchievements notice slides in at the top of the **top** screen now, not over the buttons on the bottom one |
| A new game | **New Game** from the title, let the opening run | The bottom screen shows the logo through the narration and the walk to Narshe; the party screen comes up when you can first walk |

If you have a minute more, in any slot: tap the window top left (whose turn it is): it skips to the next character who is ready. Tap **Def.** (right edge): the character defends.

What isn't here but was checked on the PC (see `ff6-coverage.md` and the picture sheets): every one of the game's 576 enemy groups played by random taps in Wait mode, in Active mode and on Rev 1; the 71 monsters with scripted moments; Morph, X-Magic, the esper, Jump, Steal, Throw, Tools, Lore and its Roulette, Dance, an imp, Umaro, statuses that take a turn away, a full and an empty item list, 9999 HP, back and pincer attacks, a fresh start from power-on.
