#!/usr/bin/env bash
# The one check before a pull request (#44, #147), run from its branch's
# worktree: the scripts' self-tests that need nothing built, every game, file and page in the
# suite (tools/suite_check.py, #99), no game data in the branch, the
# desktop build, the mapping kit's self-test (it runs the harness, so
# after the build: #228), the translations (as the i18n check does), ES-DE's files,
# the sound queue's rate, the suite (scripts/check-games.sh --changed:
# tools/regress.py's cases, with the ROMs tools/games.py finds beside the
# repository or in ~; CI can't run these: they're game data), and the
# desktop Android build (tools/androidtest, #82) when the branch changes
# Android-side code: built, plain and under the sanitizers, and run for a
# moment (tools/androidtest/smoke.sh, #120: it once crashed as the game list
# opened, and a check that only built it didn't see).
#
# The suite runs once: what the branch touches (tools/regress_changed.py
# decides: a game's own files that game; shared code the short set, which is
# the app's, the game page's and RetroAchievements' cases and each game's
# fresh boot, #215; the cores, src/emu.c and the suite's own shared parts
# every game; a test tool its own cases; docs nothing), with short soaks.
# Cases marked "heavy" (the soaks, the longest checks) are left to the heavy
# run unless the change names them (their own game's files, the pause
# menu's cases, a test tool's).
#
# Its budget is 5 minutes on an idle PC (the owner, Dec 15, 2026): it
# prints its time, and when it's over, the slowest cases, which get the
# "heavy" mark (docs/TESTING.md, The budget); no new rule is added instead.
# One check at a time on the PC (#145): a second one waits its turn.
#
# --full is the heavy run: every case with the whole soaks, the theme check
# (every UI page in the 14 Light/dark x Color combinations,
# tools/theme_check.py, #86) and the desktop Android build, whatever the
# branch touches. It runs on retrods after each merge (scripts/heavy-run.sh)
# and before a release; nobody waits on it, and it doesn't take the checks'
# turn. A case that fails there too is reported as "fails on retrods too"
# and doesn't fail a branch's check. The heavy run itself excuses nothing
# (#210), and stops at once when a core isn't built.
#
# Prints the line for the pull request template's "Host:"; fails when
# anything failed.
#
#   scripts/pr-check.sh [--full] [--no-games] [--jobs N] [--base COMMIT]
#     --full       the heavy run (a release; after a merge)
#     --no-games   skip the suite (say why in the pull request)
#     --jobs N     cases and compiles side by side (default: every thread)
#     --base C     what changed since commit C, not since the branch left
#                  retrods (a branch stacked on another; timing the check)
#     --quick      the same as no option (the name the check had before #147)
#   scripts/pr-check.sh test   its self-test
# Same idea as hakux-ds's ds/tools/pr-check.sh.
set -uo pipefail
root=$(git rev-parse --show-toplevel)
BUDGET=300   # seconds, on an idle PC

# the suite's (tools/regress.py's) summary: "passed total skipped seconds"
suite_counts() {
  sed -n 's/^\([0-9]*\) of \([0-9]*\) cases pass\(.*\) in \([0-9]*\) s (host).*/\1 \2 \3 \4/p' | tail -n 1 |
    awk '{ s = 0; if (match($0, /[0-9]+ skipped/)) s = substr($0, RSTART, RLENGTH) + 0; print $1, $2, s, $NF }'
}

# what the suite ran, from --changed's "games:" line (none: every case)
suite_scope() {
  local g
  g=$(sed -n 's/^games: //p' | tail -n 1)
  case $g in
    "") echo "every case" ;;
    all*) echo "every game" ;;
    "the short set"*) echo "$g" ;;
    none) echo "changed: none" ;;
    *) echo "changed: $g" ;;
  esac
}

# how many cases were left to the heavy run, from regress.py's "left to the heavy run:" line
suite_left() { sed -n 's/^left to the heavy run: \([0-9]*\) cases.*/\1/p' | tail -n 1; }

# the slowest cases of a run, from its "ok   id   12.3s" lines: "id 12s, id 9s ..."
suite_slowest() {
  awk '$1 ~ /^(ok|new|FAIL)$/ && $3 ~ /^[0-9.]+s$/ { print $3 + 0, $2 }' | sort -rn | head -n "${1:-5}" |
    awk '{ printf "%s%s %.0f s", (NR > 1 ? ", " : ""), $2, $1 }'
}

# minutes and seconds
mmss() { printf '%d min %02d s' $(( $1 / 60 )) $(( $1 % 60 )); }

# The heavy run and a branch's check, whole (#210): this script and
# scripts/heavy-run.sh as they are, in a repository of their own where the
# builds and the tools do nothing and the suite's result is what $w/suite
# says. The heavy run once excused its own failures by its last result.
selftest_heavy() {
  local w r out
  w=$(mktemp -d) r=$w/repo
  mkdir -p "$w/bin" "$r/scripts/ci" "$r/tools/androidtest" "$w/cores/bsnes" "$w/cores/swanstation/build-host" "$w/cores/flycast/build-host"
  touch "$w/cores/bsnes/bsnes_libretro.so" "$w/cores/swanstation/build-host/swanstation_libretro.so" "$w/cores/flycast/build-host/flycast_libretro.so"
  cp "$root"/scripts/{pr-check,heavy-run,build-cores}.sh "$r/scripts/"
  # (make and the kit's self-test each leave a line in $w/order; $w/no-build: the build fails)
  printf '#!/bin/sh\necho "make $*" >> "%s"\n[ ! -e "%s" ]\n' "$w/order" "$w/no-build" > "$w/bin/make"
  printf '#!/bin/sh\nexit 0\n' | tee "$r/scripts/ci/no-game-data.sh" "$r/scripts/ci/needed.sh" "$r/scripts/issue-names.sh" \
    "$r/tools/androidtest/build.sh" "$r/tools/androidtest/smoke.sh" > /dev/null
  printf '#!/bin/sh\ncase "$*" in *regress_changed*) exit 1 ;; *theme_check*) echo "theme check: 1 of 1 pages passed" ;; *"ramkit.py test"*) echo kit >> "%s" ;; esac\n' "$w/order" > "$w/bin/python3"
  printf '#!/bin/sh\ncat "%s"\n! grep -q "^FAIL" "%s"\n' "$w/suite" "$w/suite" > "$r/scripts/check-games.sh"
  chmod +x "$w/bin"/* "$r"/scripts/*.sh "$r"/tools/androidtest/*.sh
  echo build/ > "$r/.gitignore"
  git init -q "$r"
  git -C "$r" add .
  git -C "$r" -c user.name=test -c user.email=test@localhost -c commit.gpgsign=false commit -q -m test
  git -C "$r" update-ref refs/remotes/origin/retrods HEAD
  # (without what a heavy run around this self-test has set: it would run in that one's checkout)
  in_repo() { (cd "$r" && env -u RETRODS_HEAVY_TREE RETRODS_CORES="$w/cores" RETRODS_SELFTEST=1 PATH="$w/bin:$PATH" "$@" 2>&1); }
  first() { in_repo scripts/heavy-run.sh status | awk 'NR == 1 { print $1 }'; }
  suite() { { printf 'ok   sm-map   1.0s\n'; [ $# = 0 ] || printf 'FAIL %s   1.0s\n' "$@"; echo "$((3 - $#)) of 3 cases pass in 3 s (host)."; } > "$w/suite"; }

  suite yi-x
  in_repo scripts/heavy-run.sh --run > /dev/null
  check "heavy run: a failure" "$(first)" "FAILED"
  in_repo scripts/heavy-run.sh --run > /dev/null; out=$?
  check "heavy run: a failure the last one also had" "$out $(first)" "1 FAILED"
  check "heavy run: its cases, in status" "$(in_repo scripts/heavy-run.sh status | sed -n 's/^  cases: //p')" "yi-x"
  check "heavy run: its cases, in failed" "$(in_repo scripts/heavy-run.sh failed)" "yi-x"
  check "heavy run: every core linked" "$(cd "$r/build/host" 2>/dev/null && for c in *_libretro.so; do [ -e "$c" ] && printf '%s ' "${c%_libretro.so}"; done)" "bsnes flycast swanstation "
  out=$(in_repo scripts/pr-check.sh); check "a branch: a failure retrods has too" "$? $(grep -c '^fails on retrods too .*: yi-x$' <<< "$out")" "0 1"
  suite yi-x sm-y
  out=$(in_repo scripts/pr-check.sh); check "a branch: one of its own beside it" "$? $(grep -c '^FAILED: check-games' <<< "$out")" "1 1"
  suite; rm -f "$w/order"
  in_repo scripts/pr-check.sh > /dev/null
  check "the kit's self-test after the harness is built" "$(sed -n '/ tools$/s/.*/tools/p; /^kit$/p' "$w/order" | tr '\n' ' ')" "tools kit "
  touch "$w/no-build"; rm -f "$w/order"
  out=$(in_repo scripts/pr-check.sh); check "a failed build: left out, not passed" "$? $(grep -c '^kit$' "$w/order") $(grep -c "^Host: .*the kit's self-test left out (no build)" <<< "$out")" "1 0 1"
  rm "$w/no-build"
  # a result kept before #210: "passed", with failing cases
  sed -i 's/^result: .*/result: passed/; s/^failed: .*/failed: /' "$r/build/heavy-run/result.txt"
  check "a kept result with cases never says passed" "$(first) $(in_repo scripts/heavy-run.sh failed)" "FAILED yi-x"
  suite
  in_repo scripts/heavy-run.sh --run > /dev/null
  check "heavy run: nothing failing" "$(first) $(in_repo scripts/heavy-run.sh failed)" "passed "
  rm "$w/cores/flycast/build-host/flycast_libretro.so"
  in_repo scripts/heavy-run.sh --run > /dev/null
  out=$(in_repo scripts/heavy-run.sh status)
  check "heavy run: a missing core stops it, named" "$(awk 'NR == 1 { print $1 }' <<< "$out") $(grep -c 'FAILED: .*flycast_libretro.so' <<< "$out") $(grep -c 'the suite' "$r/build/heavy-run/log.txt")" "FAILED 1 0"
  rm -rf "$w"
}

selftest() {
  local fails=0
  check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2', wanted '$3'"; fails=$((fails + 1)); fi; }
  check "summary" "$(printf 'x\n\n37 of 38 cases pass in 212 s (host). Report: build/regress/index.html\n' | suite_counts)" "37 38 0 212"
  check "summary with skips" "$(printf '120 of 128 cases pass, 2 with pictures not approved yet, 6 skipped in 95 s (host). Report: r\n' | suite_counts)" "120 128 6 95"
  check "no summary" "$(printf 'Traceback\n' | suite_counts)" ""
  check "the games a branch touches" "$(printf 'changed since abc:\n  src/smmap.c: sm\ngames: sm ff6\n' | suite_scope)" "changed: sm ff6"
  check "shared code" "$(printf 'games: the short set\n' | suite_scope)" "the short set"
  check "shared code and a game's own" "$(printf 'games: the short set and sm ff6\n' | suite_scope)" "the short set and sm ff6"
  check "the cores" "$(printf 'games: all\n' | suite_scope)" "every game"
  check "the cores and a game's own" "$(printf 'games: all (the heavy cases too of: sm)\n' | suite_scope)" "every game"
  check "nothing touched" "$(printf 'games: none\nNothing to run: no change touches a game.\n' | suite_scope)" "changed: none"
  check "--full" "$(printf '128 of 128 cases pass in 300 s (host)\n' | suite_scope)" "every case"
  check "cases left" "$(printf 'soaks: short\nleft to the heavy run: 182 cases, 34 of them marked heavy\n' | suite_left)" "182"
  check "none said to be left" "$(printf 'soaks: short\n' | suite_left)" ""
  check "the slowest cases" "$(printf 'ok   sm-map   12.3s  SM-1\nFAIL yi-x   40.0s  YI-2\n       picture a: 3 pixels\nskip ff6-y   0.0s\nok   smw-z   7.5s\n' | suite_slowest 2)" "yi-x 40 s, sm-map 12 s"
  check "minutes and seconds" "$(mmss 247)" "4 min 07 s"
  selftest_heavy
  [ "$fails" = 0 ] && echo "self-test: all passed" || { echo "self-test: $fails failed"; return 1; }
}

# (RETRODS_SELFTEST: the check its own self-test runs doesn't start another)
[ "${1:-}" = test ] && { [ -n "${RETRODS_SELFTEST:-}" ] || selftest; exit; }

games_on=1 full=0 jobs=$(nproc) since=""
while [ $# -gt 0 ]; do
  case $1 in
    --no-games) games_on=0; shift ;;
    --full) full=1; shift ;;
    --quick) shift ;;
    --jobs) jobs=${2:?--jobs needs a number}; shift 2 ;;
    --base) since=$(git rev-parse --verify "${2:?--base needs a commit}^{commit}") || exit 2; shift 2 ;;
    *) echo "pr-check: unknown option $1" >&2; exit 2 ;;
  esac
done
cd "$root"
# (the suite's own default: the threads less one, so the PC stays usable)
cj=$(( jobs > 1 ? jobs - 1 : 1 ))
[ "$jobs" = "$(nproc)" ] || cj=$jobs

# One check at a time on the PC (#145): two side by side each took half as
# long again, and a soak hit its time limit. The lock is the repository's
# (every worktree's checks share it); the heavy run doesn't take it.
if [ "$full" = 0 ]; then
  lock="$(git rev-parse --path-format=absolute --git-common-dir)/retrods-check.lock"
  exec 9> "$lock"
  if ! flock -n 9; then
    echo "another check is running on this PC ($(cat "$lock.who" 2>/dev/null || echo "?")): waiting for its turn (not counted in this check's time)"
    w0=$(date +%s); flock 9; echo "waited $(mmss $(( $(date +%s) - w0 )))"
  fi
  echo "$(basename "$root"), since $(date '+%H:%M')" > "$lock.who"
fi
t0=$(date +%s)
load0=$(cut -d' ' -f1 /proc/loadavg)
log=$(mktemp -d)
failed=()
parts=()
step() { echo; echo "== $1   [$(( $(date +%s) - t0 )) s in]"; }

# every core linked into this checkout (#210: one made before Flycast never
# got its link, and each Dreamcast case failed on its own, run after run)
if [ "$full" = 1 ] && [ "$games_on" = 1 ] && ! cores=$(scripts/build-cores.sh link 2>&1); then
  echo "$cores"
  echo "FAILED: a core is missing, nothing was run: $(tail -n 1 <<< "$cores")" >&2
  exit 1
fi

step "self-tests (those that need nothing built)"
st=0 sn=0
for s in "bash scripts/ci/no-game-data.sh test" "bash scripts/ci/needed.sh test" "bash scripts/issue-names.sh test" "bash scripts/pr-check.sh test" \
         "python3 tools/suite_check.py test" "python3 tools/mic_check.py test" "python3 tools/hooks/pre_bash.py --self-test" "python3 tools/regress.py --self-test"; do
  sn=$((sn + 1))
  if $s > "$log/selftest.log" 2>&1; then st=$((st + 1)); else failed+=("self-test: $s"); tail -n 5 "$log/selftest.log"; fi
done
echo "$st of $sn passed"
parts+=("self-tests $st of $sn")

step "every game, file and page in the suite (tools/suite_check.py, #99)"
if python3 tools/suite_check.py > "$log/suite-check.log" 2>&1; then
  nw=$(grep -c '^warn ' "$log/suite-check.log")
  grep '^warn ' "$log/suite-check.log"
  parts+=("suite check passed$([ "$nw" != 0 ] && echo " ($nw warnings)")"); echo "passed ($nw warnings)"
else
  failed+=("suite check ($log/suite-check.log: what's missing, docs/TESTING.md's Adding a game to the suite)"); parts+=("suite check FAILED")
  grep -E '^(FAIL|warn) |^Traceback|Error' "$log/suite-check.log"
fi

step "no game data in the branch"
base=$(git merge-base origin/retrods HEAD)
if bash scripts/ci/no-game-data.sh "$base" HEAD; then parts+=("no game data"); else failed+=("no-game-data"); parts+=("game data FOUND"); fi
[ -z "$(git status --porcelain --untracked-files=no)" ] || echo "(changes not committed: not in the pull request, not checked)"

step "the desktop build"
if make -j"$jobs" > "$log/build.log" 2>&1 && make -j"$jobs" tools >> "$log/build.log" 2>&1; then
  w=$(grep -c 'warning:' "$log/build.log")
  parts+=("build ($w warnings in what was compiled)"); built=1
  echo "built; $w warnings in what was compiled ($log/build.log)"
else
  failed+=("build ($log/build.log)"); parts+=("build FAILED"); tail -n 20 "$log/build.log"
fi

step "the mapping kit's self-test, on the harness just built (tools/ramkit.py test, #228)"
if [ "${built:-0}" = 1 ]; then
  # (its Ghidra part, 50 seconds where Ghidra is installed: only when the
  # branch changes it, tools/regress_changed.py ghidra; --full always)
  [ "$full" = 1 ] || python3 tools/regress_changed.py ghidra $since > /dev/null || export RAMKIT_NO_GHIDRA=1
  if python3 tools/ramkit.py test > "$log/ramkit.log" 2>&1; then
    parts+=("the kit's self-test passed"); tail -n 1 "$log/ramkit.log"
  else
    failed+=("self-test: python3 tools/ramkit.py test ($log/ramkit.log)"); parts+=("the kit's self-test FAILED"); tail -n 5 "$log/ramkit.log"
  fi
else
  parts+=("the kit's self-test left out (no build)"); echo "left out: the desktop build failed, and it runs the harness"
fi
# the desktop Android build (#82), plain and under the sanitizers (#120),
# about a minute and a half on two cores, when the branch changes
# Android-side code (tools/regress_changed.py android) or with --full:
# beside the steps below, its result read (and the builds run for a moment)
# before the summary
ab="" askip=0
if [ "$full" = 0 ] && ! andr=$(python3 tools/regress_changed.py android $since); then
  askip=1
elif [ "${built:-0}" = 1 ]; then
  [ "$full" = 1 ] || echo "Android-side changes: $(echo $andr)"
  # (built isn't running: it crashed as the game list opened for days, #120.
  # Its run follows its build here, beside the suite: nothing waits on it)
  ( tools/androidtest/build.sh plain asan > "$log/androidtest.log" 2>&1 || exit 3
    tools/androidtest/smoke.sh > "$log/androidtest-smoke.log" 2>&1 || exit 4 ) &
  ab=$!
  echo "the desktop Android build (tools/androidtest/build.sh plain asan, then smoke.sh) runs beside the next steps"
fi

step "ES-DE's files (make test-esde, with ES-DE's lists from ../test-data/es-de)"
if make -j"$jobs" test-esde > "$log/esde.log" 2>&1; then
  n=$(sed -n 's/^\([0-9]* of [0-9]*\) passed$/\1/p' "$log/esde.log" | tail -n 1)
  grep -q '^skipped' "$log/esde.log" && n="$n, ES-DE's own lists not found"
  parts+=("ES-DE $n"); echo "passed ($n)"
else
  failed+=("test-esde ($log/esde.log)"); parts+=("ES-DE FAILED"); grep FAIL "$log/esde.log" | head
fi

step "the sound queue's rate control (make test-audiorate: half an hour at the Duo's paces, issue #75)"
if make -j"$jobs" test-audiorate > "$log/audiorate.log" 2>&1; then
  parts+=("sound rate passed"); echo "passed"
else
  failed+=("test-audiorate ($log/audiorate.log)"); parts+=("sound rate FAILED"); grep FAIL "$log/audiorate.log" | head
fi

step "a game's voice read from its disc, issue #263 (make test-sap)"
if make -j"$jobs" test-sap > "$log/sap.log" 2>&1; then
  n=$(sed -n 's/^\([0-9]* of [0-9]*\) passed$/\1/p' "$log/sap.log" | tail -n 1)
  parts+=("voice $n"); echo "passed ($n)"
else
  failed+=("test-sap ($log/sap.log)"); parts+=("voice FAILED"); grep FAIL "$log/sap.log" | head
fi

step "the microphone's rules, issue #268 (tools/mic_check.py; make test-mic)"
if python3 tools/mic_check.py > "$log/mic.log" 2>&1 && make -j"$jobs" test-mic >> "$log/mic.log" 2>&1; then
  parts+=("microphone's rules hold"); echo "passed"
else
  failed+=("the microphone's rules ($log/mic.log)"); parts+=("MICROPHONE'S RULES BROKEN"); grep -v '^ok' "$log/mic.log" | head
fi

step "the updater's versions, issue #159 (make test-version: a beta is offered its release)"
if make -j"$jobs" test-version > "$log/version.log" 2>&1; then
  n=$(sed -n 's/^\([0-9]* of [0-9]*\) passed$/\1/p' "$log/version.log" | tail -n 1)
  parts+=("versions $n"); echo "passed ($n)"
else
  failed+=("test-version ($log/version.log)"); parts+=("versions FAILED"); grep FAIL "$log/version.log" | head
fi

step "Dreamcast VMU cards and the VMU Pro sync's rule, issue #175 (make test-vmu)"
if make -j"$jobs" test-vmu > "$log/vmu.log" 2>&1; then
  n=$(sed -n 's/^\([0-9]*\) passed, 0 failed$/\1/p' "$log/vmu.log" | tail -n 1)
  parts+=("VMU $n"); echo "passed ($n)"
else
  failed+=("test-vmu ($log/vmu.log)"); parts+=("VMU FAILED"); grep FAIL "$log/vmu.log" | head
fi

step "translations (as CI's i18n check)"
if python3 tools/i18n.py test > "$log/i18n.log" 2>&1 && python3 tools/i18n.py all >> "$log/i18n.log" 2>&1 &&
   git diff --exit-code --quiet -- assets/i18n/retrods.pot src/i18n_data.c src/i18n_data.h &&
   make -j"$jobs" test-i18n >> "$log/i18n.log" 2>&1; then
  # (a text with no translation reads in English: said, not a failure, #251)
  tm=$(sed -n 's/^translations missing: //p' "$log/i18n.log" | tail -n 1)
  parts+=("i18n passed (translations missing: ${tm:-?})"); echo "passed (translations missing: ${tm:-?})"
else
  failed+=("i18n ($log/i18n.log; tools/i18n.py all and commit what it changes)"); parts+=("i18n FAILED")
  tail -n 10 "$log/i18n.log"; git diff --stat -- assets/i18n/retrods.pot src/i18n_data.c src/i18n_data.h
fi

step "the suite (scripts/check-games.sh$([ "$full" = 1 ] && echo ": every case, the whole soaks" || echo " --changed: what the branch touches, short soaks"))"
slowest=""
if [ "$games_on" = 0 ]; then
  parts+=("check-games skipped (--no-games)")
else
  if [ "$full" = 1 ]; then sargs=(); else sargs=(--changed $since); fi
  RETRODS_JOBS=$jobs scripts/check-games.sh "${sargs[@]}" -j "$cj" > "$log/games.log" 2>&1; gc=$?
  grep -E '^(changed since|games:|soaks:|left to|Nothing to run|FAIL|new |skip |       )|cases pass' "$log/games.log"
  scope=$(suite_scope < "$log/games.log")
  soaks=$(sed -n 's/^soaks: //p' "$log/games.log" | tail -n 1)
  left=$(suite_left < "$log/games.log")
  slowest=$(suite_slowest 6 < "$log/games.log")
  read -r gp gt gs gsec < <(suite_counts < "$log/games.log") || true
  if [ "$gc" = 0 ] && grep -q '^Nothing to run' "$log/games.log"; then
    parts+=("check-games, $scope: nothing to run")
  elif [ "$gc" = 0 ] && [ -n "${gt:-}" ]; then
    parts+=("check-games, $scope: $gp of $gt cases$([ "${gs:-0}" != 0 ] && echo " ($gs skipped: no ROM here)") in ${gsec} s, soaks: ${soaks:-?}$([ -n "$left" ] && echo ", $left cases left to the heavy run")")
  else
    # a case that fails on retrods too (the heavy run's kept result,
    # scripts/heavy-run.sh) isn't this branch's to fix and doesn't fail its
    # check (#147): sessions spent 3 to 16 minutes each finding that out.
    # Never with --full: that result is the heavy run's own last one, and it
    # said "passed" with 11 cases failing (#210)
    mine=$(awk '$1 == "FAIL" { print $2 }' "$log/games.log" | sort -u)
    theirs=""
    [ "$full" = 1 ] || theirs=$(scripts/heavy-run.sh failed 2>/dev/null | sort -u)
    both=$(comm -12 <(echo "$mine") <(echo "$theirs") | sed '/^$/d' | tr '\n' ' ' | sed 's/ $//')
    only=$(comm -23 <(echo "$mine") <(echo "$theirs") | sed '/^$/d' | tr '\n' ' ' | sed 's/ $//')
    unapproved=$(grep -c '^new ' "$log/games.log")
    [ -z "$both" ] || echo "fails on retrods too (the heavy run, scripts/heavy-run.sh status): $both"
    if [ -n "${gt:-}" ] && [ -n "$both" ] && [ -z "$only" ] && [ "$unapproved" = 0 ]; then
      parts+=("check-games, $scope: $gp of $gt cases in ${gsec} s, soaks: ${soaks:-?}; the rest fail on retrods too, not this branch's: $both")
    else
      failed+=("check-games ($log/games.log; build/regress/index.html)")
      parts+=("check-games, $scope: ${gp:-?} of ${gt:-?} cases FAILED${both:+ ($both on retrods too)}")
    fi
  fi
fi

if [ "$full" = 1 ]; then
  step "the theme check (tools/theme_check.py: every UI page in the 14 colour combinations)"
  if [ "$games_on" = 0 ]; then
    parts+=("themes skipped (--no-games)")
  else
    python3 tools/theme_check.py -j "$cj" > "$log/themes.log" 2>&1; tc=$?
    grep -E '^(theme check|no longer found|FAILED)' "$log/themes.log"
    read -r tp tt < <(sed -n 's/^theme check: \([0-9]*\) of \([0-9]*\) pages passed.*/\1 \2/p' "$log/themes.log") || true
    nk=$(sed -n 's/^theme check: .*, \([0-9]*\) known findings.*/\1/p' "$log/themes.log")
    if grep -q '^theme check: no Super Mario World' "$log/themes.log"; then
      parts+=("themes skipped (no Super Mario World ROM)")
    elif [ "$tc" = 0 ] && [ -n "${tt:-}" ]; then
      parts+=("themes $tp of $tt pages (${nk:-0} known findings, tests/theme-known.json)")
    else
      failed+=("themes ($log/themes.log; build/themes/report.txt, sheets in build/themes/sheets)")
      parts+=("themes ${tp:-?} of ${tt:-?} pages FAILED")
    fi
  fi
elif ui=$(python3 tools/regress_changed.py ui $since); then
  # (the whole theme check is the heavy run's, about 5 minutes: here, the pages the branch changed, by the session)
  echo
  echo "note: the branch changes what the theme check draws ($(echo $ui | cut -c1-200)): run it on the pages you changed,"
  echo "      tools/theme_check.py --pages NAME,NAME (--list names them); the whole run is the heavy run's, after the merge"
  parts+=("themes: the pages changed, by hand (the whole run after the merge)")
fi

step "the desktop Android build (tools/androidtest/build.sh, then smoke.sh: the list, Settings, a game, quit)"
if [ "$askip" = 1 ]; then
  echo "skipped: nothing Android-side changed (tools/regress_changed.py's ANDROID list, the sources with __ANDROID__; --full builds it)"
  parts+=("androidtest: skipped (no Android changes)")
elif [ -z "$ab" ]; then
  failed+=("androidtest (no desktop build)"); parts+=("androidtest: not built"); echo "not built: the desktop build failed"
else
  wait "$ab"; arc=$?
  if [ "$arc" = 0 ]; then
    sm=$(sed -n 's/^androidtest smoke: \([0-9]* of [0-9]* runs\) passed.*/\1/p' "$log/androidtest-smoke.log")
    parts+=("androidtest: built, ran ($sm)"); tail -n 1 "$log/androidtest-smoke.log"
  elif [ "$arc" = 4 ]; then
    failed+=("androidtest ran and failed ($log/androidtest-smoke.log)"); parts+=("androidtest: built, its run FAILED")
    grep -A 6 '^FAIL' "$log/androidtest-smoke.log" | head -n 30
  else
    failed+=("androidtest ($log/androidtest.log)"); parts+=("androidtest: FAILED")
    grep -E 'error|undefined reference' "$log/androidtest.log" | head -n 10
  fi
fi

total=$(( $(date +%s) - t0 ))
echo
if [ "$full" = 1 ]; then
  echo "($(mmss "$total") in all: the heavy run)"
  parts+=("the heavy run, $(mmss "$total")")
else
  echo "($(mmss "$total") in all; the budget is $(mmss "$BUDGET") on an idle PC; the load was $load0 as it started)"
  parts+=("$(mmss "$total") (budget $(mmss "$BUDGET"))")
  if [ "$total" -gt "$BUDGET" ]; then
    echo "OVER THE BUDGET by $(mmss $(( total - BUDGET )))$(awk -v l="$load0" 'BEGIN { if (l > 2) print " (the PC was busy as it started: time it again when idle)" }')."
    [ -z "$slowest" ] || echo "  the slowest cases: $slowest"
    echo "  If the PC was idle, the slowest get \"heavy\": true (docs/TESTING.md, The budget). It isn't a failure of this branch."
  fi
fi
echo "Host: ${parts[0]}$(printf '; %s' "${parts[@]:1}")"
if [ "${#failed[@]}" -gt 0 ]; then
  echo "FAILED: $(printf '%s; ' "${failed[@]}")" >&2
  exit 1
fi
