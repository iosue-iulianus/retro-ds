# Final Fantasy VI on the Duo: what to try

For someone who doesn't know the game. Ten battles are waiting in the save state slots (Load, Slot 0 to 9); each line says what you should see and what to tap. The game is on the top screen, the battle page on the bottom one. Nothing here needs knowing how to play: if a line doesn't match what happens, that's the bug to report (the slot number and what you saw is enough).

In every battle: the top screen shows the fight, with a list of your four characters under it (name, HP, MP, a bar that fills until it's their turn). The bottom screen shows whose turn it is top left and big buttons to tap. A hand marks where the game's own cursor is; the D-pad and A, B still work as in the game.

Your own Final Fantasy saves on the Duo were backed up before these went on (`test-data/duo-backups/`, the newest folder).

| Slot | What it is | Do this | You should see |
|---|---|---|---|
| 0 | An ordinary turn (Terra) | Tap **Fight**, then one of the two **Brawler** buttons | The top right window says Fight and Brawler; she attacks that enemy. The page stays still for a moment, then shows the next character's buttons (it must not flick back through other pages) |
| 0 | A long list | Load slot 0 again. Tap **Item**. Hold **Down** on the D-pad for a few seconds | The list scrolls smoothly. It must stay the item list the whole time (before, it flashed to the command buttons while scrolling). Past the last item the game's own list goes on with empty rows (as on a Super Nintendo), and the page counter at the bottom grows with it (1/14 at first, 20/20 far down): that's the game's list, not a fault. **Back** returns to the commands |
| 0 | A healing item | Tap **Item**, tap **Tonic** (or any item in white), then tap one of the four names at the bottom | The names are your characters; the one you tap is healed (a green number on the top screen) |
| 1 | The other command layout (a cross) | Tap **Row** (left edge) | Terra walks to the back (or front) row and her turn ends. No other menu may open (before, this started a different command) |
| 2 | A boss that talks first | Just look, then press **A** a few times | "VICKS: Hold it!" is written at the bottom of the top screen (before, it was hidden and the game looked frozen). Each A shows the next box of the speech (there are about eight); when the talking is over the party list is back and a turn starts. While they talk, the game's own window is what you see there: nothing is drawn over it |
| 3 | Gogo, who can have any commands | Tap **Blitz**, then tap **Pummel** | Eight moves, each with a code of arrows. The page presses the code for you: he punches. **SwdTech** is grey and does nothing when tapped (he holds no sword) |
| 4 | Cyan's sword bar | Tap **SwdTech**, then tap the third name (**Slash**) | A bar fills from left to right, again and again. The name you tapped turns yellow; when the bar reaches it he does the move |
| 5 | A very long list (Gau) | Tap **Rage**. Hold **Down** | Monster names, two across, 26 pages (the counter says 1/26). It scrolls to the end and stops. Tap a name, then tap **GAU** at the bottom (the hand is on him): he turns into that monster and fights by himself from then on |
| 6 | Everyone in armour | Tap **MagiTek** | Terra has eight attacks. Tap **Back**, tap **Def.** (right edge); on the next character's turn tap **MagiTek**: four attacks, with empty places where Terra's others are |
| 7 | The slot machine (Setzer) | Tap **Slot**, then tap anywhere on the bottom screen four times, slowly | The game's own three reels appear on the bottom screen (this one isn't redrawn). Each tap stops a reel; then something happens on the top screen |
| 8 | A dead character | Tap **Item**, **Fenix Down**, then **LOCKE** at the bottom | Locke (0 HP in the list) gets up. Edgar is a zombie and never gets a turn |
| 9 | Your party on both sides of the enemies | Tap **Magic**, tap **Cure** (top left), then tap **SABIN** at the bottom | The four names are all there though the characters stand on two sides; Sabin is healed |

## New since the first list (Dec 8)

The list of your four characters under the fight is now drawn only while RetroDS recognizes the game's own windows behind it (by their letters, in the game's picture). These need a person's eye:

| Where | Do this | You should see |
|---|---|---|
| Slot 0, or any | Play two or three turns, watching the list under the fight on the top screen | The list stays put through a whole turn. It must not blink to the game's own blue windows and back. At the very start of a battle the game's own windows show for about a second before the list: that's meant |
| Slot 2 | (the boss that talks, as above) | The speech is never hidden, and the list comes back by itself when the talking ends |
| Any slot | Open RetroDS's menu, **This game**, set **Party list on the game screen** to **Off**, go back | The top screen now shows the game's own battle windows, nothing over them; the bottom screen's buttons work as before. Set it back to **On**: the list is back |
| Any slot | In RetroDS's menu: **System**, the last row, **Submit a bug report** | A note screen; when saved it says where (RetroDS/bug-reports). The report holds the ten seconds before the menu opened |
| The game list | **START** (Settings), **System**, **Submit a bug report** | Android's own text box for the note (this one can't be tried by a script: say if it looks wrong or the keyboard covers it); then "saved" with the folder. It's a report of the app: no game in it |
| A new game | From the title choose **New Game** and let the opening run | The bottom screen shows the logo through the narration and the walk to Narshe (before: a party screen with "?????"). The party screen comes up when you can first walk |
| Your own save | **Continue**, pick a save, walk about; open the game's menu with **X** | Walking: your party on the bottom screen. With the game's menu open: the menu itself on the bottom screen, the logo on top |

If you have a minute more, in any slot: tap the window top left (whose turn it is): it skips to the next character who is ready. Tap **Def.** (right edge): the character defends.

What isn't here but was checked on the PC (see `ff6-coverage.md` and the picture sheets): every one of the game's 576 enemy groups played by random taps in Wait mode, in Active mode and on Rev 1; the 71 monsters with scripted moments; Morph, X-Magic, the esper, Jump, Steal, Throw, Tools, Lore and its Roulette, Dance, an imp, Umaro, statuses that take a turn away, a full and an empty item list, 9999 HP, back and pincer attacks, a fresh start from power-on.
