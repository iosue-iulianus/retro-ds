#!/bin/sh
# The suite: builds the app, the
# harness and their sanitizer builds, then runs the scenario suite
# (tools/regress.py: every game's cases in tests/regress/, which include
# tools/check_games.py's checks). The ROMs are found by tools/games.py
# (beside the repo, or $RETRODS_ROMS); a game whose ROM isn't here is
# skipped and said so. Test states, saves and goldens: ../test-data.
#
#   scripts/check-games.sh                 every case, the whole soaks (the
#                                          heavy run's suite)
#   scripts/check-games.sh --changed       what this branch touches, with short
#                                          soaks; shared code: the short set
#                                          (#215); the cores: every game but
#                                          the cases marked "heavy" (#147)
#   scripts/check-games.sh --fast          every case but the heavy ones
#   scripts/check-games.sh sm 'yi-*'       games' tags, case ids or globs
#   scripts/check-games.sh --uncovered     the rules no case checks
#   scripts/check-games.sh --list
#
# As before, with ROMs named it runs tools/check_games.py's checks alone:
#   scripts/check-games.sh --alttp ROM [--alttprr ROM] --sm ROM --smw ROM [--yi ROM] --ff6 ROM [--sotn CUE] [--only items,smmap,...]
set -e
cd "$(dirname "$0")/.."
# (on every core: on one, a fresh worktree's builds took 3.5 minutes, #94)
j=-j${RETRODS_JOBS:-$(nproc)}
make $j >/dev/null
# beside each other, each in a folder of its own (one after another they
# were 2.5 minutes of a fresh worktree's first check, #147): the harness
# and its sanitizers' build (libasan may be missing), the app as a local
# build (the cases with "app": "local"), the app under the sanitizers (the
# soaks and the fresh boots)
( make $j tools >/dev/null && { make $j tools-asan >/dev/null 2>&1 || true; } ) & bt=$!
make $j app-local >/dev/null & bl=$!
( make $j app-asan >/dev/null 2>&1 || true ) & ba=$!
wait $bt; wait $bl; wait $ba
for a in "$@"; do
	case "$a" in
	--alttp|--alttprr|--sm|--smw|--yi|--ff6|--sotn|--only) exec python3 tools/check_games.py "$@" ;;
	esac
done
python3 tools/regress.py --self-test >/dev/null || { python3 tools/regress.py --self-test; exit 1; }
exec python3 tools/regress.py "$@"
