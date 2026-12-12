#!/bin/sh
# The one command before anything reaches the owner: builds the app, the
# harness and their sanitizer builds, then runs the scenario suite
# (tools/regress.py: every game's cases in tests/regress/, which include
# tools/check_games.py's checks). The ROMs are found by tools/games.py
# (beside the repo, or $RETRODS_ROMS); a game whose ROM isn't here is
# skipped and said so. Test states, saves and goldens: ../test-data.
#
#   scripts/check-games.sh                 every case (a pass on a clean
#                                          tree writes build/verified/<commit>)
#   scripts/check-games.sh --changed       only the games this branch touches
#   scripts/check-games.sh --changed --quick  the same with short soaks even
#                                          for every game: a stamp marked quick,
#                                          for a Duo build (#106)
#   scripts/check-games.sh --fast          without the slow cases (soaks)
#   scripts/check-games.sh sm 'yi-*'       games' tags, case ids or globs
#   scripts/check-games.sh --uncovered     the rules no case checks
#   scripts/check-games.sh --list
#
# As before, with ROMs named it runs tools/check_games.py's checks alone:
#   scripts/check-games.sh --alttp ROM --sm ROM --smw ROM [--yi ROM] --ff6 ROM [--sotn CUE] [--only items,smmap,...]
set -e
cd "$(dirname "$0")/.."
# (on every core: on one, a fresh worktree's builds took 3.5 minutes, #94)
j=-j$(nproc)
make $j >/dev/null
make $j tools >/dev/null
# (the app as a local build: the cases with "app": "local")
make $j app-local >/dev/null
# (the sanitizers' builds, for the soaks: libasan may be missing)
make $j tools-asan >/dev/null 2>&1 || true
make $j app-asan >/dev/null 2>&1 || true
for a in "$@"; do
	case "$a" in
	--alttp|--sm|--smw|--yi|--ff6|--sotn|--only) exec python3 tools/check_games.py "$@" ;;
	esac
done
python3 tools/regress.py --self-test >/dev/null || { python3 tools/regress.py --self-test; exit 1; }
exec python3 tools/regress.py "$@"
