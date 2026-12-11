#!/bin/sh
# look: the real app without a screen at the Duo's two screen sizes, both
# screens in one picture as the player holds them, or a frame sheet
# (tools/look.py has the script's lines and the options).
#
#   scripts/look.sh GAME STATE [SCRIPT] [--out DIR] [--set key=value ...]
#   scripts/look.sh sm crateria-ship "60 TAP:top:0.78,0.93; 90 SHOT:samus"
#
# After a change, run it on the scenarios the change touches, open the
# pictures, and write down what you expected and what you saw.
set -e
cd "$(dirname "$0")/.."
make -j"$(nproc)" >/dev/null
exec python3 tools/look.py "$@"
