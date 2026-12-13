#!/usr/bin/env bash
# Everything to check before a pull request (#44), run from its branch's
# worktree: the CI scripts' self-tests, no game data in the branch, the
# desktop build, the desktop Android build (tools/androidtest, #82: CI has
# no desktop build, so it's kept building here), the translations (as the
# i18n check does), the suite
# (scripts/check-games.sh: tools/regress.py's cases, with the ROMs
# tools/games.py finds beside the repository or in ~; CI can't run these:
# they're game data) and the theme check (every UI page in the 14
# Light/dark x Color combinations, tools/theme_check.py, #86), and that
# every game, file and page is in the suite (tools/suite_check.py, #99).
#
# The suite runs once (#94): the games the branch touches (check-games.sh
# --changed: tools/regress_changed.py decides, and shared code, the
# Makefile or the test tools themselves mean every game), or every case
# with --full (before a release, always). On a clean tree its pass leaves
# the commit's stamp (build/verified/<commit>), which the stop hook and
# scripts/verified.sh accept: no second run before stopping or building.
#
# A run of the games a branch touches has short soaks (each soak's first
# seconds); every game (shared code changed) and --full the whole soaks.
# The theme check runs when the branch changes what it draws
# (tools/regress_changed.py's UI list), and always with --full (#96). The
# desktop Android build likewise, when the branch changes Android-side code
# (its ANDROID list and the sources with an #ifdef __ANDROID__, #82).
#
# --quick (#106) is the check before a Duo build, a few minutes: the same
# steps, but the suite's soaks short even when every game runs (shared code
# changed) and no theme check; its stamp is marked quick, which
# scripts/install-duo.sh and the stop hook take and a pull request doesn't
# (scripts/verified.sh --full). The full check runs once, before the pull
# request, after the owner's Duo feedback is in.
#
# Prints the line for the pull request template's "Host:", saying which
# suite, which soaks and whether the theme check ran; fails when anything
# failed.
#
#   scripts/pr-check.sh [--quick | --full] [--no-games]
#     --quick      before a Duo build: short soaks for every game, no theme
#                  check; the Host: line starts "quick check" (not for a PR)
#     --full       every game's cases with the whole soaks, the theme check
#                  and the desktop Android build, whatever the branch
#                  touches (a release)
#     --no-games   skip the suite and the theme check (say why in the pull request)
#   scripts/pr-check.sh test   its self-test
# Same idea as hakux-ds's ds/tools/pr-check.sh.
set -uo pipefail
root=$(git rev-parse --show-toplevel)

# the suite's (tools/regress.py's) summary: "passed total skipped seconds"
suite_counts() {
  sed -n 's/^\([0-9]*\) of \([0-9]*\) cases pass\(.*\) in \([0-9]*\) s (host).*/\1 \2 \3 \4/p' | tail -n 1 |
    awk '{ s = 0; if (match($0, /[0-9]+ skipped/)) s = substr($0, RSTART, RLENGTH) + 0; print $1, $2, s, $NF }'
}

# which games the suite ran, from --changed's "games:" line (none: a full run)
suite_scope() {
  local g
  g=$(sed -n 's/^games: //p' | tail -n 1)
  case $g in
    "") echo "full" ;;
    all*) echo "full (shared code changed)" ;;
    none) echo "changed: none" ;;
    *) echo "changed: $g" ;;
  esac
}

selftest() {
  local fails=0
  check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2', wanted '$3'"; fails=$((fails + 1)); fi; }
  check "summary" "$(printf 'x\n\n37 of 38 cases pass in 212 s (host). Report: build/regress/index.html\n' | suite_counts)" "37 38 0 212"
  check "summary with skips" "$(printf '120 of 128 cases pass, 2 with pictures not approved yet, 6 skipped in 95 s (host). Report: r\n' | suite_counts)" "120 128 6 95"
  check "no summary" "$(printf 'Traceback\n' | suite_counts)" ""
  check "the games a branch touches" "$(printf 'changed since abc:\n  src/smmap.c: sm\ngames: sm ff6\n' | suite_scope)" "changed: sm ff6"
  check "shared code" "$(printf 'games: all (shared code changed)\n' | suite_scope)" "full (shared code changed)"
  check "nothing touched" "$(printf 'games: none\nNothing to run: no change touches a game.\n' | suite_scope)" "changed: none"
  check "--full" "$(printf '128 of 128 cases pass in 300 s (host)\n' | suite_scope)" "full"
  [ "$fails" = 0 ] && echo "self-test: all passed" || { echo "self-test: $fails failed"; return 1; }
}

[ "${1:-}" = test ] && { selftest; exit; }

games_on=1 full=0 quick=0
while [ $# -gt 0 ]; do
  case $1 in
    --no-games) games_on=0; shift ;;
    --full) full=1; shift ;;
    --quick) quick=1; shift ;;
    *) echo "pr-check: unknown option $1" >&2; exit 2 ;;
  esac
done
[ "$full$quick" = 11 ] && { echo "pr-check: --quick or --full, not both" >&2; exit 2; }
cd "$root"
t0=$(date +%s)
log=$(mktemp -d)
failed=()
parts=()
step() { echo; echo "== $1   [$(( $(date +%s) - t0 )) s in]"; }

step "self-tests"
st=0 sn=0
for s in "bash scripts/ci/no-game-data.sh test" "bash scripts/ci/needed.sh test" "bash scripts/issue-names.sh test" "bash scripts/pr-check.sh test" \
         "python3 tools/suite_check.py test"; do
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
if make -j"$(nproc)" > "$log/build.log" 2>&1 && make -j"$(nproc)" tools >> "$log/build.log" 2>&1; then
  w=$(grep -c 'warning:' "$log/build.log")
  parts+=("build ($w warnings in what was compiled)"); built=1
  echo "built; $w warnings in what was compiled ($log/build.log)"
else
  failed+=("build ($log/build.log)"); parts+=("build FAILED"); tail -n 20 "$log/build.log"
fi
# the desktop Android build (#82), about a minute on one core, when the
# branch changes Android-side code (tools/regress_changed.py android) or
# with --full: beside the steps below, its result read before the summary
ab="" askip=0
if [ "$full" = 0 ] && ! andr=$(python3 tools/regress_changed.py android); then
  askip=1
elif [ "${built:-0}" = 1 ]; then
  [ "$full" = 1 ] || echo "Android-side changes: $(echo $andr)"
  tools/androidtest/build.sh > "$log/androidtest.log" 2>&1 &
  ab=$!
  echo "the desktop Android build (tools/androidtest/build.sh) runs beside the next steps"
fi

step "ES-DE's files (make test-esde, with ES-DE's lists from ../test-data/es-de)"
if make -j"$(nproc)" test-esde > "$log/esde.log" 2>&1; then
  n=$(sed -n 's/^\([0-9]* of [0-9]*\) passed$/\1/p' "$log/esde.log" | tail -n 1)
  grep -q '^skipped' "$log/esde.log" && n="$n, ES-DE's own lists not found"
  parts+=("ES-DE $n"); echo "passed ($n)"
else
  failed+=("test-esde ($log/esde.log)"); parts+=("ES-DE FAILED"); grep FAIL "$log/esde.log" | head
fi

step "the sound queue's rate control (make test-audiorate: half an hour at the Duo's paces, issue #75)"
if make test-audiorate > "$log/audiorate.log" 2>&1; then
  parts+=("sound rate passed"); echo "passed"
else
  failed+=("test-audiorate ($log/audiorate.log)"); parts+=("sound rate FAILED"); grep FAIL "$log/audiorate.log" | head
fi

step "translations (as CI's i18n check)"
if python3 tools/i18n.py test > "$log/i18n.log" 2>&1 && python3 tools/i18n.py all >> "$log/i18n.log" 2>&1 &&
   git diff --exit-code --quiet -- assets/i18n/retrods.pot src/i18n_data.c src/i18n_data.h &&
   make -j"$(nproc)" test-i18n >> "$log/i18n.log" 2>&1; then
  parts+=("i18n passed"); echo "passed"
else
  failed+=("i18n ($log/i18n.log; tools/i18n.py all and commit what it changes)"); parts+=("i18n FAILED")
  tail -n 10 "$log/i18n.log"; git diff --stat -- assets/i18n/retrods.pot src/i18n_data.c src/i18n_data.h
fi

step "the suite (scripts/check-games.sh$([ "$full" = 1 ] && echo ", every case" || echo " --changed: the games the branch touches"))"
if [ "$games_on" = 0 ]; then
  parts+=("check-games skipped (--no-games)")
else
  [ -z "$(git status --porcelain)" ] || echo "(the tree isn't clean: no stamp for this run; commit, then run again)"
  if [ "$full" = 1 ]; then sargs=(); else sargs=(--changed); fi
  [ "$quick" = 0 ] || sargs+=(--quick)
  scripts/check-games.sh "${sargs[@]}" > "$log/games.log" 2>&1; gc=$?
  grep -E '^(changed since|games:|soaks:|Nothing to run|FAIL|new |skip |       )|cases pass|^stamp|^no stamp' "$log/games.log"
  scope=$(suite_scope < "$log/games.log")
  soaks=$(sed -n 's/^soaks: //p' "$log/games.log" | tail -n 1)
  read -r gp gt gs gsec < <(suite_counts < "$log/games.log") || true
  if [ "$gc" = 0 ] && grep -q '^Nothing to run' "$log/games.log"; then
    parts+=("check-games, $scope: nothing to run")
  elif [ "$gc" = 0 ] && [ -n "${gt:-}" ]; then
    parts+=("check-games, $scope: $gp of $gt cases$([ "${gs:-0}" != 0 ] && echo " ($gs skipped: no ROM here)") in ${gsec} s, soaks: ${soaks:-?}")
  else
    failed+=("check-games ($log/games.log; build/regress/index.html)")
    parts+=("check-games, $scope: ${gp:-?} of ${gt:-?} cases FAILED")
  fi
fi

step "the theme check (tools/theme_check.py: every UI page in the 14 colour combinations)"
if [ "$games_on" = 0 ]; then
  parts+=("themes skipped (--no-games)")
elif [ "$quick" = 1 ]; then
  echo "skipped: the quick check (the full check runs it before the pull request)"
  parts+=("themes: skipped (quick)")
elif [ "$full" = 0 ] && ! ui=$(python3 tools/regress_changed.py ui); then
  echo "skipped: nothing the theme check draws changed (tools/regress_changed.py's UI list; --full runs it)"
  parts+=("themes: skipped (no UI changes)")
else
  [ "$full" = 1 ] || echo "UI changed: $(echo $ui)"
  python3 tools/theme_check.py > "$log/themes.log" 2>&1; tc=$?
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

step "the desktop Android build (tools/androidtest/build.sh)"
if [ "$askip" = 1 ]; then
  echo "skipped: nothing Android-side changed (tools/regress_changed.py's ANDROID list, the sources with __ANDROID__; --full builds it)"
  parts+=("androidtest: skipped (no Android changes)")
elif [ -z "$ab" ]; then
  failed+=("androidtest (no desktop build)"); parts+=("androidtest: not built"); echo "not built: the desktop build failed"
elif wait "$ab"; then
  parts+=("androidtest: built"); echo "built"
else
  failed+=("androidtest ($log/androidtest.log)"); parts+=("androidtest: FAILED")
  grep -E 'error|undefined reference' "$log/androidtest.log" | head -n 10
fi

# (#106: with --no-games, say whether this commit's stamp is a pull request's)
if [ "$quick" = 0 ] && [ "$games_on" = 0 ]; then
  st="build/verified/$(git rev-parse HEAD)"
  [ -f "$st" ] || python3 tools/regress.py --carry-stamp > /dev/null 2>&1 || true
  if [ ! -f "$st" ]; then echo; echo "note: the suite hasn't passed on this commit; a pull request needs the full check"
  elif grep -Eq '"scope": "(full, short soaks|[^"]*, quick")' "$st"; then echo; echo "note: this commit has only the quick check's stamp; a pull request needs the full check"
  fi
fi
echo
echo "($(( $(date +%s) - t0 )) s in all)"
echo "Host: $([ "$quick" = 1 ] && echo "quick check (before the Duo, not for a pull request): ")${parts[0]}$(printf '; %s' "${parts[@]:1}")"
if [ "${#failed[@]}" -gt 0 ]; then
  echo "FAILED: $(printf '%s; ' "${failed[@]}")" >&2
  exit 1
fi
