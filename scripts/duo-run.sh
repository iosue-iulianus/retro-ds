#!/bin/sh
# Runs an input script inside RetroDS on the Duo, over adb, and pulls back
# both screens' pictures and the frame times (tools/duo_run.py has the
# details and the options). The same script as scripts/look.sh takes.
#
#   scripts/duo-run.sh GAME STATE [SCRIPT] [--host] [--set key=value ...]
#   scripts/duo-run.sh sm crateria-ship "60 TAP:top:0.78,0.93; 120 SHOT:samus"
#   scripts/duo-run.sh ff6 device:slot3 "300 SHOT:battle"
#
# It stops if RetroDS is in front (the owner may be playing), mutes the
# media volume and puts it back, runs in RetroDS/test-run (never the
# owner's states, saves or settings; it checks them before and after), and
# leaves RetroDS closed.
set -e
cd "$(dirname "$0")/.."
exec python3 tools/duo_run.py "$@"
