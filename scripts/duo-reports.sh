#!/bin/bash
# Pulls the bug reports on the Duo (RetroDS/bug-reports/*.zip) into
# ../test-data/duo-reports/, the ones not there yet, and says how to play
# each back (tools/replay.py). Nothing on the Duo is changed or deleted.
#
#   scripts/duo-reports.sh          pull the new ones
#   scripts/duo-reports.sh --now    with a game playing on the Duo: make a
#                                   report of the last seconds now (as the
#                                   pause menu's Submit a Bug Report, with
#                                   no note), then pull it
#   scripts/duo-reports.sh --replay pull, then replay each new one here
set -euo pipefail
cd "$(dirname "$0")/.."
ADB="${ADB:-/mnt/c/ProgramData/chocolatey/bin/adb.exe}"
serial="${RETRODS_DUO:-$("$ADB" devices | tr -d '\r' | awk 'NR > 1 && $2 == "device" { print $1; exit }')}"
[ -n "$serial" ] || { echo "duo-reports: no device (adb.exe devices; the Duo's wireless debugging port changes)" >&2; exit 1; }
a() { "$ADB" -s "$serial" "$@"; }
home=/storage/emulated/0/RetroDS
out=../test-data/duo-reports
mkdir -p "$out"

if [ "${1:-}" = "--now" ]; then
	if ! a shell 'dumpsys activity activities | grep -E "ResumedActivity:"' | grep -q RetroDsActivity; then
		echo "duo-reports: RetroDS isn't open on the Duo: a game has to be playing" >&2
		exit 1
	fi
	before="$(a shell "ls -1 '$home/bug-reports' 2>/dev/null" | tr -d '\r' | grep -c '\.zip$' || true)"
	a shell "echo report > $home/.capture"
	for _ in $(seq 1 30); do
		sleep 0.5
		now="$(a shell "ls -1 '$home/bug-reports' 2>/dev/null" | tr -d '\r' | grep -c '\.zip$' || true)"
		[ "$now" != "$before" ] && break
	done
	[ "$now" != "$before" ] || { echo "duo-reports: no report after 15 s (the menu open? RetroDS's log: $(a shell "grep -E 'remote capture|bug report' $home/retrods.log | tail -n 2")" >&2; exit 1; }
fi

new=()
while IFS= read -r f; do
	[ -n "$f" ] || continue
	if [ ! -f "$out/$f" ]; then
		a pull "$home/bug-reports/$f" "$(wslpath -w "$(realpath "$out")")\\$f" < /dev/null > /dev/null && new+=("$out/$f")
	fi
done < <(a shell "ls -1 '$home/bug-reports' 2>/dev/null" | tr -d '\r' | grep '\.zip$' || true)

echo "duo-reports: ${#new[@]} new report(s) in $out"
for f in "${new[@]}"; do
	echo "  $f"
	if [ "${1:-}" = "--replay" ] || [ "${2:-}" = "--replay" ]; then
		python3 tools/replay.py "$f" || true
	else
		echo "    replay: tools/replay.py '$f'   (a test of it: --case ID --rule RULE)"
	fi
done
