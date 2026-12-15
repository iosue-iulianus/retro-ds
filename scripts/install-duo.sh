#!/bin/bash
# Installs an APK on the Duo over RetroDS (scripts/build-local.sh's, or a
# CI build's), as CLAUDE.md's device loop says:
# - not while RetroDS is the app in front (the owner is playing): it stops,
#   unless FORCE=1;
# - the owner's states and saves backed up first, read-only, into
#   ../test-data/duo-backups/<date-time>/ (states/: RetroDS/states' states,
#   their thumbnails' .ra, undos, per-game .cfg and records; snes/ and psx/:
#   the battery saves and records beside the ROMs);
# - the tree clean (what's installed is a commit's build);
# - then adb install -r (the same signing key: data and settings stay).
#   scripts/install-duo.sh [APK]   (default: dist/retrods-*-android.apk)
set -euo pipefail
cd "$(dirname "$0")/.."
# What's installed is a commit's build: the tree must be clean (nothing else
# is asked: no suite run, no notes file, #147).
[ "${1:-}" != "--force" ] || { echo "install-duo: --force is gone: the install asks only for a clean tree (FORCE=1 is for installing while RetroDS is in front)" >&2; exit 2; }
[ -z "$(git status --porcelain)" ] || { echo "install-duo: the tree has uncommitted changes (commit them, build again: what's installed must be a commit's build)" >&2; git status --short >&2; exit 1; }
ADB="${ADB:-/mnt/c/ProgramData/chocolatey/bin/adb.exe}"
apk="${1:-$(ls dist/retrods-*-android.apk 2>/dev/null | head -n 1)}"
[ -f "$apk" ] || { echo "install-duo: no APK (build one: scripts/build-local.sh)" >&2; exit 1; }
serial="${RETRODS_DUO:-$("$ADB" devices | tr -d '\r' | awk 'NR > 1 && $2 == "device" { print $1; exit }')}"
[ -n "$serial" ] || { echo "install-duo: no device (adb.exe devices; the Duo's wireless debugging port changes)" >&2; exit 1; }
a() { "$ADB" -s "$serial" "$@"; }

if a shell 'dumpsys activity activities | grep -E "ResumedActivity:"' | grep -q RetroDsActivity && [ "${FORCE:-0}" != 1 ]; then
	echo "install-duo: RetroDS is open on the Duo (the owner may be playing): not installing (FORCE=1 to anyway)" >&2
	exit 2
fi

out="../test-data/duo-backups/$(date '+%Y-%m-%d-%H%M')"
mkdir -p "$out/states" "$out/snes" "$out/psx"
pull() { # pull every file of a folder on the Duo matching a pattern
	a shell "ls '$1' 2>/dev/null" | tr -d '\r' | grep -E "$2" | while IFS= read -r f; do
		a pull "$1/$f" "$3/" < /dev/null > /dev/null 2>&1 || echo "install-duo: couldn't back up $f" >&2
	done
}
pull /storage/emulated/0/RetroDS/states '\.(state|state\.ra|state\.undo|cfg|smw|yi|alttp1)$' "$out/states"
pull /storage/emulated/0/ROMs/snes '\.(srm|smw|yi|alttp1)$' "$out/snes"
pull /storage/emulated/0/ROMs/psx '\.(srm|mcd)$' "$out/psx"
chmod -R a-w "$out"
echo "install-duo: $(find "$out" -type f | wc -l) files backed up to $out" >&2

a install -r "$(wslpath -w "$(realpath "$apk")")" | tail -n 1
a shell dumpsys package io.github.iosue_iulianus.retrods | tr -d '\r' | grep -E "versionCode|lastUpdateTime" | head -n 2
# for scripts/status.sh: what the Duo has, from which branch and commit
echo "$(date '+%Y-%m-%d %H:%M') $(basename "$apk") from $(git rev-parse --abbrev-ref HEAD) $(git rev-parse --short HEAD)" >> ../duo-installs.log
