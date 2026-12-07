#!/bin/sh
# The second screens' regression check (tools/check_games.py): builds the
# harness, then runs the games' checks against the test states. Run it
# before merging a branch that touches a second screen.
#
#   scripts/check-games.sh --alttp ROM --sm ROM --smw ROM [--yi ROM] --ff6 ROM [--sotn CUE] [--core SO] [--data DIR] [--out DIR] [--only items,smmap,...]
#
# ROMs: A Link to the Past (USA), Super Metroid (JU), Super Mario
# World (USA), Yoshi's Island (USA) and Final Fantasy III (USA) 1.0, as
# played (a game whose ROM isn't given is skipped); --core: the bsnes to
# use (default build/host/bsnes_libretro.so; one built with this branch's
# patch); --sotn: Symphony of the Night (USA)'s .cue for the
# RetroAchievements checks on the PlayStation (its core in
# ../cores/swanstation, the BIOS in ..). Test states: ../test-data.
set -e
cd "$(dirname "$0")/.."
make tools >/dev/null
# (the soak runs use the sanitizers' harness when it builds: libasan may be missing)
make tools-asan >/dev/null 2>&1 || true
exec python3 tools/check_games.py "$@"
