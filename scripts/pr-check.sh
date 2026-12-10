#!/usr/bin/env bash
# Everything to check before a pull request (#44), run from its branch's
# worktree: the CI scripts' self-tests, no game data in the branch, the
# desktop build, the translations (as the i18n check does), the second
# screens' checks (scripts/check-games.sh) with the player's ROMs found
# beside the repository or in ~ (by their CRC32, CLAUDE.md's game identity;
# CI can't run these: they're game data) and the theme check (every UI page
# in the 14 Light/dark x Color combinations, tools/theme_check.py, #86).
# Prints the line for the pull request template's "Host:"; fails when
# anything failed.
#
#   scripts/pr-check.sh [--no-games] [--core SO]
#     --no-games   skip check-games.sh and the theme check (say why in the pull request)
#     --core SO    the bsnes core (default $RETRODS_CORES/bsnes/bsnes_libretro.so,
#                  RETRODS_CORES defaulting to ../cores)
#   scripts/pr-check.sh test   its self-test
# Same idea as hakux-ds's ds/tools/pr-check.sh.
set -uo pipefail
root=$(git rev-parse --show-toplevel)
ws=$(dirname "$(dirname "$(git rev-parse --path-format=absolute --git-common-dir)")")

# the games check-games.sh takes, by the CRC32 of the ROM as played
# (copier header stripped): option CRC name
games='--sm D63ED5F8 Super_Metroid_(JU)
--alttp 777AAC2F A_Link_to_the_Past_(USA)
--smw B19ED489 Super_Mario_World_(USA)
--yi D138F224 Yoshi'"'"'s_Island_(USA)'

# the CRC32 of each ROM given, as played: "CRC path" lines
rom_crcs() {
  python3 -I -c '
import sys, zlib
for p in sys.argv[1:]:
    try:
        d = open(p, "rb").read()
    except OSError:
        continue
    if len(d) % 1024 == 512:
        d = d[512:]
    print("%08X %s" % (zlib.crc32(d) & 0xFFFFFFFF, p))' "$@"
}

# the first ROM in DIRS (one level deep, .sfc or .smc) whose CRC is CRC
find_rom() {
  local crc=$1 d; shift
  for d in "$@"; do
    [ -d "$d" ] || continue
    find "$d" -maxdepth 1 -type f \( -iname '*.sfc' -o -iname '*.smc' \) -print0 |
      xargs -0 -r bash -c "$(declare -f rom_crcs); rom_crcs \"\$@\"" _ |
      awk -v c="$crc" '$1 == c { sub(/^[^ ]+ /, ""); print; exit }' | grep . && return 0
  done
  return 1
}

# check_games.py's summary: "passed total"
games_counts() { sed -n 's/^\([0-9]*\) of \([0-9]*\) checks passed.*/\1 \2/p' | tail -n 1; }

selftest() {
  local t fails=0
  t=$(mktemp -d)
  trap 'rm -rf "$t"' RETURN
  check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2', wanted '$3'"; fails=$((fails + 1)); fi; }
  check "summary" "$(printf 'x\n\n37 of 38 checks passed\n' | games_counts)" "37 38"
  check "no summary" "$(printf 'Traceback\n' | games_counts)" ""
  mkdir -p "$t/a" "$t/b"
  printf 'abc' > "$t/a/plain.sfc"                                     # CRC32 352441C2
  { head -c 512 /dev/zero; printf 'abc'; head -c 1021 /dev/zero; } > "$t/b/headered.SMC"
  want=$(python3 -I -c 'import zlib; print("%08X" % (zlib.crc32(b"abc" + bytes(1021)) & 0xFFFFFFFF))')
  check "crc" "$(rom_crcs "$t/a/plain.sfc" | cut -d' ' -f1)" "352441C2"
  check "crc without the copier header" "$(rom_crcs "$t/b/headered.SMC" | cut -d' ' -f1)" "$want"
  check "found in the second folder" "$(find_rom "$want" "$t/a" "$t/b")" "$t/b/headered.SMC"
  check "found in the first" "$(find_rom 352441C2 "$t/none" "$t/a" "$t/b")" "$t/a/plain.sfc"
  check "not found" "$(find_rom 00000000 "$t/a" "$t/b" || echo none)" "none"
  [ "$fails" = 0 ] && echo "self-test: all passed" || { echo "self-test: $fails failed"; return 1; }
}

[ "${1:-}" = test ] && { selftest; exit; }

games_on=1
cores=${RETRODS_CORES:-$ws/cores}
core=$cores/bsnes/bsnes_libretro.so
while [ $# -gt 0 ]; do
  case $1 in
    --no-games) games_on=0; shift ;;
    --core) core=${2:?--core needs a core}; shift 2 ;;
    *) echo "pr-check: unknown option $1" >&2; exit 2 ;;
  esac
done
cd "$root"
log=$(mktemp -d)
failed=()
parts=()
step() { echo; echo "== $1"; }

step "self-tests"
st=0 sn=0
for s in "scripts/ci/no-game-data.sh test" "scripts/ci/needed.sh test" "scripts/issue-names.sh test" "scripts/pr-check.sh test"; do
  sn=$((sn + 1))
  if bash $s > "$log/selftest.log" 2>&1; then st=$((st + 1)); else failed+=("self-test: $s"); tail -n 5 "$log/selftest.log"; fi
done
echo "$st of $sn passed"
parts+=("self-tests $st of $sn")

step "no game data in the branch"
base=$(git merge-base origin/retrods HEAD)
if bash scripts/ci/no-game-data.sh "$base" HEAD; then parts+=("no game data"); else failed+=("no-game-data"); parts+=("game data FOUND"); fi
[ -z "$(git status --porcelain --untracked-files=no)" ] || echo "(changes not committed: not in the pull request, not checked)"

step "the desktop build"
if make -j"$(nproc)" > "$log/build.log" 2>&1 && make tools >> "$log/build.log" 2>&1; then
  w=$(grep -c 'warning:' "$log/build.log")
  parts+=("build ($w warnings in what was compiled)")
  echo "built; $w warnings in what was compiled ($log/build.log)"
else
  failed+=("build ($log/build.log)"); parts+=("build FAILED"); tail -n 20 "$log/build.log"
fi

step "ES-DE's files (make test-esde, with ES-DE's lists from ../test-data/es-de)"
if make test-esde > "$log/esde.log" 2>&1; then
  n=$(sed -n 's/^\([0-9]* of [0-9]*\) passed$/\1/p' "$log/esde.log" | tail -n 1)
  grep -q '^skipped' "$log/esde.log" && n="$n, ES-DE's own lists not found"
  parts+=("ES-DE $n"); echo "passed ($n)"
else
  failed+=("test-esde ($log/esde.log)"); parts+=("ES-DE FAILED"); grep FAIL "$log/esde.log" | head
fi

step "translations (as CI's i18n check)"
if python3 tools/i18n.py test > "$log/i18n.log" 2>&1 && python3 tools/i18n.py all >> "$log/i18n.log" 2>&1 &&
   git diff --exit-code --quiet -- assets/i18n/retrods.pot src/i18n_data.c src/i18n_data.h &&
   make test-i18n >> "$log/i18n.log" 2>&1; then
  parts+=("i18n passed"); echo "passed"
else
  failed+=("i18n ($log/i18n.log; tools/i18n.py all and commit what it changes)"); parts+=("i18n FAILED")
  tail -n 10 "$log/i18n.log"; git diff --stat -- assets/i18n/retrods.pot src/i18n_data.c src/i18n_data.h
fi

step "second screens (scripts/check-games.sh)"
if [ "$games_on" = 0 ]; then
  parts+=("check-games skipped (--no-games)")
else
  args=() have=() missing=()
  while read -r opt crc name; do
    if rom=$(find_rom "$crc" "$ws" "$HOME"); then args+=("$opt" "$rom"); have+=("${opt#--}")
    else missing+=("${name//_/ }"); fi
  done <<< "$games"
  cue=$(find "$ws" "$HOME" -maxdepth 2 -type f -name '*Symphony of the Night (USA).cue' 2>/dev/null | head -n 1)
  [ -n "$cue" ] && { args+=(--sotn "$cue"); have+=(sotn); } || missing+=("Symphony of the Night (USA)")
  [ "${#missing[@]}" = 0 ] || echo "not found beside the repository or in ~ (skipped): ${missing[*]}"
  if [ "${#have[@]}" = 0 ]; then
    failed+=("check-games: no ROMs found"); parts+=("check-games: no ROMs")
  else
    [ -f "$core" ] || echo "no core at $core (RETRODS_CORES or --core)"
    scripts/check-games.sh --core "$core" "${args[@]}" 2>&1 | tee "$log/games.log" | grep -E 'FAIL|checks passed' || true
    read -r gp gt < <(games_counts < "$log/games.log") || true
    if [ -n "${gt:-}" ] && [ "$gp" = "$gt" ]; then
      parts+=("check-games $gp of $gt (${have[*]})")
    else
      failed+=("check-games ($log/games.log)"); parts+=("check-games ${gp:-?} of ${gt:-?} (${have[*]})")
    fi
  fi
fi

step "the theme check (tools/theme_check.py: every UI page in the 14 colour combinations)"
if [ "$games_on" = 0 ]; then
  parts+=("themes skipped (--no-games)")
else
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

echo
echo "Host: ${parts[0]}$(printf '; %s' "${parts[@]:1}")"
if [ "${#failed[@]}" -gt 0 ]; then
  echo "FAILED: $(printf '%s; ' "${failed[@]}")" >&2
  exit 1
fi
