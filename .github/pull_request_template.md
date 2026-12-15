## What and why

<!-- What this changes, in a player's terms first, and why. "Fixes #N" closes an issue when it's merged. -->

## How it was checked

<!-- Say where each result comes from: host (the desktop build, the harness) or device (which handheld). -->

- **Host:** <!-- the line scripts/pr-check.sh prints, counts included -->
- **Device:** <!-- which handheld, what you did; or "waiting on the owner's Duo" -->

- [ ] Built and run on the desktop
- [ ] Tried on a device: <!-- which one, and what you did -->
- [ ] `scripts/check-games.sh` passes, if a second screen changed
- [ ] Screenshots of anything that looks different (both screens)
- **Pictures looked at:** <!-- for a change to what's drawn: which look pictures or cases were opened at full size, what was expected and seen; or "nothing drawn changed" -->

## Before asking for a review

- [ ] A change to what a game shows starts with its rules in `docs/games/<game>.md`
- [ ] Writes to a game's memory only through `emu_apply`, and listed in the game's page
- [ ] New player-facing text goes through `tr()` / `N_()`, and `python3 tools/i18n.py all` has been run
- [ ] No ROMs, BIOS files, save states or cores in the commits
- [ ] No new dependencies

<!-- See wiki/Philosophy.md for how second screens are meant to work. -->
