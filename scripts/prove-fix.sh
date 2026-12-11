#!/bin/bash
# Shows that a case catches the bug a commit fixed: the case run on this
# tree with that commit taken out (a throwaway worktree: HEAD with the fix
# reverted, built there) must FAIL, and on this tree must pass. The test
# for a test: a case that passes both ways proves nothing.
#
#   scripts/prove-fix.sh FIX_COMMIT CASE [CASE ...]
#   scripts/prove-fix.sh e4beda3 sotn-fresh-boot
#   scripts/prove-fix.sh --patch tests/regress/unfix/NAME.patch CASE [CASE ...]
#
# --patch: for a fix whose commit can't be taken out by itself any more
# (later work builds on it), or whose commit also added its case (reverting
# it takes the case away, and the suite passes for the wrong reason): a
# diff kept in tests/regress/unfix/ that takes just the fix's code out of
# HEAD. If it no longer applies, the code it undoes has moved: make it again.
#
# The worktree is under /tmp and removed afterwards (KEEP=1 keeps it). It
# uses this tree's deps and cores, and ../test-data and the ROMs as usual.
# Commit your work first: the worktree is made from HEAD.
set -euo pipefail
cd "$(dirname "$0")/.."
root="$PWD"
patch=
if [ "${1:-}" = "--patch" ]; then
	patch="$(realpath "${2:?--patch needs a file}")"; shift 2
	[ $# -gt 0 ] || { echo "prove-fix: --patch FILE CASE..." >&2; exit 1; }
	sha="$(basename "$patch" .patch)"
else
	fix="$1"; shift
	[ $# -gt 0 ] || { echo "prove-fix: FIX_COMMIT CASE..." >&2; exit 1; }
	sha="$(git rev-parse --short "$fix")"
fi
wt="$(mktemp -d /tmp/prove-fix-XXXXXX)"
trap '[ "${KEEP:-0}" = 1 ] || { git worktree remove --force "$wt" >/dev/null 2>&1 || true; rm -rf "$wt"; }' EXIT
git worktree add --detach "$wt" HEAD >/dev/null 2>&1
if [ -n "$patch" ]; then
	if ! git -C "$wt" apply "$patch" >/dev/null 2>&1; then
		echo "prove-fix: $patch doesn't apply to HEAD (the code it undoes has moved: make the patch again)" >&2
		exit 3
	fi
	echo "prove-fix: building HEAD with $sha.patch applied (the fix's code taken out)" >&2
else
	if ! git -C "$wt" revert -n "$fix" >/dev/null 2>&1; then
		echo "prove-fix: $sha doesn't revert cleanly on HEAD (later work builds on it): $(git -C "$wt" diff --name-only --diff-filter=U | tr '\n' ' ')" >&2
		exit 3
	fi
	echo "prove-fix: building HEAD without $sha ($(git log -1 --format=%s "$fix"))" >&2
fi
ln -sfn "$root/deps" "$wt/deps"
make -C "$wt" -j"$(nproc)" >/dev/null 2>&1 || { echo "prove-fix: the tree without $sha doesn't build" >&2; exit 3; }
make -C "$wt" -j"$(nproc)" tools >/dev/null 2>&1
make -C "$wt" -j"$(nproc)" app-local >/dev/null 2>&1 || true
# (the sanitizers' builds too, when this tree has them: cases that need them)
[ -x build/asan/retrods ] && make -C "$wt" -j"$(nproc)" app-asan >/dev/null 2>&1 || true
[ -x build/host/retrods-harness-asan ] && make -C "$wt" -j"$(nproc)" tools-asan >/dev/null 2>&1 || true
for so in bsnes_libretro.so swanstation_libretro.so; do ln -sf "$(readlink -f "$root/build/host/$so")" "$wt/build/host/$so"; done
export RETRODS_DATA="${RETRODS_DATA:-$(dirname "$root")/test-data}" RETRODS_ROMS="${RETRODS_ROMS:-$(dirname "$root")}"
without=0
python3 "$wt/tools/regress.py" "$@" --no-stamp --report "$wt/report" > "$wt/out.txt" 2>&1 || without=$?
grep -E '^(ok|FAIL|new|skip) |^       ' "$wt/out.txt" | sed 's/^/  without the fix: /'
with=0
python3 tools/regress.py "$@" --no-stamp > "$wt/out2.txt" 2>&1 || with=$?
grep -E '^(ok|FAIL|new|skip) ' "$wt/out2.txt" | sed 's/^/  with the fix:    /'
if [ "$without" != 0 ] && [ "$with" = 0 ]; then
	echo "PROVED: without $sha the suite fails, with it it passes"
else
	echo "NOT PROVED: without the fix exit $without, with it exit $with (a case that passes without the fix doesn't check it)"
	exit 1
fi
