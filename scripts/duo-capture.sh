#!/bin/bash
# Takes a clip or a screenshot on the Duo from here, as the menu's Save
# Clip / Take Screenshot would, and pulls it into ../showcase/ (beside the
# repo: game footage is never committed). For social posts, reels and the
# README; tools/social_clip.py makes the posting formats.
#
#   scripts/duo-capture.sh clip [NAME]   the last 15 s / 30 s / minute (Video clips must be on)
#   scripts/duo-capture.sh shot [NAME]   both screens as they are now
#
# A game has to be playing (the menu closed). RetroDS looks for
# RetroDS/.capture about once a second (game.c, remote_capture), saves to
# Pictures/RetroDS, which this waits on; the file is kept there too.
# Out: ../showcase/clips/ or ../showcase/shots/, named NAME if given.
set -euo pipefail
cd "$(dirname "$0")/.."
what="${1:-clip}"
name="${2:-}"
case "$what" in
clip) ext=mp4 out=../showcase/clips ;;
shot) ext=png out=../showcase/shots ;;
*) echo "duo-capture: clip or shot" >&2; exit 1 ;;
esac
ADB="${ADB:-/mnt/c/ProgramData/chocolatey/bin/adb.exe}"
serial="${RETRODS_DUO:-$("$ADB" devices | tr -d '\r' | awk 'NR > 1 && $2 == "device" { print $1; exit }')}"
[ -n "$serial" ] || { echo "duo-capture: no device (adb.exe devices; the Duo's wireless debugging port changes)" >&2; exit 1; }
a() { "$ADB" -s "$serial" "$@"; }
dir=/storage/emulated/0/Pictures/RetroDS
home=/storage/emulated/0/RetroDS

if ! a shell 'dumpsys activity activities | grep -E "ResumedActivity:"' | grep -q RetroDsActivity; then
	echo "duo-capture: RetroDS isn't open on the Duo: start a game" >&2
	exit 1
fi
list() { a shell "ls -1 '$dir' 2>/dev/null" | tr -d '\r' | grep -E "\.$ext\$" || true; }
before="$(list)"
a shell "echo $what > $home/.capture"

new=
for _ in $(seq 1 60); do
	sleep 0.5
	new="$(comm -13 <(printf '%s\n' "$before" | sort) <(list | sort) | tail -n 1)"
	[ -n "$new" ] && break
done
if [ -z "$new" ]; then
	echo "duo-capture: nothing new in Pictures/RetroDS after 30 s. RetroDS's log says:" >&2
	a shell "grep -E 'remote capture|clips:' $home/retrods.log | tail -n 4" >&2
	exit 1
fi
# (a clip is written on a thread: wait until its size stops changing)
size=-1
for _ in $(seq 1 40); do
	now="$(a shell "stat -c %s '$dir/$new'" | tr -d '\r')"
	[ "$now" = "$size" ] && [ "$now" != 0 ] && break
	size="$now"
	sleep 0.5
done
mkdir -p "$out"
dest="$out/${name:+$name.$ext}"
[ -n "$name" ] || dest="$out/$new"
a pull "$dir/$new" "$dest" > /dev/null
echo "$(realpath "$dest")"
