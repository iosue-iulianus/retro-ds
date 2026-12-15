#!/bin/sh
# Runs the desktop Android build for a moment (#120): the game list, Settings
# and a page of it, a game and its pause menu, then quit. Every build there
# is (build/host/retrods-android, and -asan: build.sh asan), each with the
# GPU's renderer (as a device draws) and the software one, side by side. A
# crash, a sanitizer's report or a run that didn't reach its end fails it.
#
# The -asan build runs with detect_stack_use_after_return on: the recorded
# draws read a caller's texture pair again when the frame is played back, and
# a pair in a local (the list's logo, #120) is only sometimes a crash without
# it. It runs as the suite does (RETRODS_SYNC=1: the logo made as the list
# opens, not on a thread that finishes when it finishes), or the same run
# draws the logo one time and not the next. With one of the suite's ROMs
# here (tools/games.py) the list has a game and the run goes into it;
# without, the list and Settings only.
#
#   tools/androidtest/smoke.sh     (scripts/pr-check.sh runs it after build.sh)
# Its folders and logs: build/androidtest-smoke/BUILD-RENDERER/ (out.log).
set -u
cd "$(dirname "$0")/../.."
root=$(pwd)
work=$root/build/androidtest-smoke
rm -rf "$work"
mkdir -p "$work"

rom=""
for tag in sm smw alttp yi ff6; do
	rom=$(python3 tools/games.py "$tag" 2>/dev/null | head -n 1) && [ -f "$rom" ] && break
	rom=""
done

# (ticks, then what's pressed; SHOT's pictures land in the run's folder)
if [ -n "$rom" ]; then
	last=pause
	cat > "$work/script.txt" <<'EOF'
60 SHOT:list
70 START
74 -
100 SHOT:settings
104 A
108 -
130 SHOT:settings-page
134 B
138 -
150 B
154 -
170 SHOT:list-again
174 A
178 -
420 SHOT:game
424 HOME
428 -
460 SHOT:pause
470 QUIT
EOF
else
	last=settings-page
	echo "no ROM of the suite's here (tools/games.py): the list without a game, and Settings"
	cat > "$work/script.txt" <<'EOF'
60 SHOT:list
70 START
74 -
100 SHOT:settings
104 A
108 -
130 SHOT:settings-page
140 QUIT
EOF
fi

run_one() { # BUILD RENDERER
	d=$work/$1-$2
	mkdir -p "$d/roms" "$d/st" "$d/sav" "$d/home" "$d/second"
	[ -z "$rom" ] || ln -s "$rom" "$d/roms/"
	cd "$d" || return 1
	RETRODS_SYNC=1 ASAN_OPTIONS=detect_leaks=0:detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1 \
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=$2 \
	RETRODS_WINDOW=1024x768 STUB_SECOND=1280x960 RETRODS_HOME=$d/home SHOTDIR=$d/second \
	timeout 120 "$root/build/host/$1" --state-dir="$d/st" --rom-dir="$d/roms" --save_dir="$d/sav" \
		--update_check=0 --input-script="$work/script.txt" > out.log 2>&1
	rc=$?
	why=""
	[ "$rc" = 0 ] || why="exit $rc"
	grep -q 'ERROR: AddressSanitizer\|runtime error:' out.log && why="${why:+$why, }a sanitizer's report"
	grep -q "^screenshot .* -> $last\$" out.log || why="${why:+$why, }never reached \"$last\""
	if [ -n "$why" ]; then
		echo "FAIL $1, $2: $why ($d/out.log)"
		grep -m 1 -A 6 'ERROR: AddressSanitizer\|runtime error:' out.log | cut -c1-160 | sed 's/^/     /'
		return 1
	fi
	echo "ok   $1, $2"
}

pids="" n=0
for b in retrods-android retrods-android-asan; do
	[ -x "build/host/$b" ] || continue
	for r in opengles2 software; do
		run_one "$b" "$r" &
		pids="$pids $!"
		n=$((n + 1))
	done
done
[ "$n" -gt 0 ] || { echo "no build/host/retrods-android (tools/androidtest/build.sh)" >&2; exit 1; }
bad=0
for p in $pids; do wait "$p" || bad=$((bad + 1)); done
if [ "$bad" -gt 0 ]; then
	echo "androidtest smoke: $bad of $n runs FAILED"
	exit 1
fi
echo "androidtest smoke: $n of $n runs passed ($([ -n "$rom" ] && echo "the list, Settings, a game, its pause menu" || echo "the list and Settings, no game"))"
