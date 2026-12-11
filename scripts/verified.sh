#!/bin/bash
# Is this commit ready to be built for, or installed on, the Duo? Called by
# scripts/build-local.sh and scripts/install-duo.sh before they do anything
# (the owner, Dec 8, 2026: sessions always go through the toolchain). Yes if:
#
#  1. the tree is clean (what's built is a commit);
#  2. the suite passed on this very commit: build/verified/<commit>, written
#     by scripts/check-games.sh (the whole suite, or --changed: the games the
#     branch touches; not --fast, not a hand-picked part). A quick run's
#     stamp (scripts/pr-check.sh --quick, #106) is enough for a Duo build;
#     with --full, only a full one is (a pull request: scripts/pr-check.sh
#     without --quick). A commit that
#     changes nothing the suite runs (a hook, the wiki, the Android build
#     scripts: tools/regress_changed.py's rules) has no run of its own: it
#     carries the stamp of the last commit the suite passed on, if nothing
#     the suite runs changed in between; and a commit the suite passed on
#     in another worktree of the repository (after a fast-forward, say) has
#     that stamp here too (tools/regress.py --carry-stamp does both);
#  3. the look pictures were written up: build/look-notes.md exists, isn't
#     empty, and is newer than the last commit that changed src/ (what was
#     expected, what was seen, for the scenarios the change touches).
#
#   scripts/verified.sh                    says what's missing, exits 1
#   scripts/verified.sh --full             the same, a quick stamp not enough
#   scripts/verified.sh --force "reason"   passes anyway, and logs the reason
#                                          (build/verified/forced.log)
#
# This can check that a notes file was written, not that the pictures were
# really looked at: it makes skipping a deliberate act, not an impossible one.
set -euo pipefail
cd "$(dirname "$0")/.."
force= full=
[ "${1:-}" = "--full" ] && { full=1; shift; }
[ "${1:-}" = "--force" ] && force="${2:-}"
head="$(git rev-parse HEAD)"
miss=()
[ -z "$(git status --porcelain)" ] || miss+=("the tree has uncommitted changes (commit them: what's built must be a commit)")
stamp="build/verified/$head"
# (a commit stamped in another worktree, or one that changed nothing the suite runs: its stamp found or carried forward)
carried=
[ -f "$stamp" ] || carried="$(python3 tools/regress.py --carry-stamp 2>/dev/null || true)"
if [ ! -f "$stamp" ]; then
	miss+=("the suite hasn't passed on this commit (${head:0:10}): scripts/check-games.sh (or --changed)${carried:+ [$carried]}")
elif grep -q '"scope": "partial\|without the slow cases' "$stamp"; then
	miss+=("the suite's run on this commit was only a part ($(grep -o '"scope": "[^"]*"' "$stamp")): scripts/check-games.sh (or --changed)")
elif [ -n "$full" ] && grep -Eq '"scope": "(full, short soaks|[^"]*, quick")' "$stamp"; then
	miss+=("the suite's run on this commit was the quick one ($(grep -o '"scope": "[^"]*"' "$stamp")): a pull request needs the full check, scripts/pr-check.sh")
fi
notes=build/look-notes.md
last_src="$(git log -1 --format=%ct -- src/ 2>/dev/null || echo 0)"
if [ ! -s "$notes" ]; then
	miss+=("no look notes ($notes): run scripts/look.sh on the scenarios the change touches, look, and write what you expected and saw")
elif [ "$(stat -c %Y "$notes")" -lt "${last_src:-0}" ]; then
	miss+=("the look notes ($notes) are older than the last change to src/: look again and write them up")
fi
if [ ${#miss[@]} -eq 0 ]; then
	[ -z "$carried" ] || echo "verified: $carried" >&2
	exit 0
fi
if [ -n "$force" ]; then
	mkdir -p build/verified
	printf '%s %s forced: %s (missing: %s)\n' "$(date '+%Y-%m-%d %H:%M:%S')" "${head:0:10}" "$force" "$(IFS=';'; echo "${miss[*]}")" >> build/verified/forced.log
	echo "verified: FORCED ($force); logged in build/verified/forced.log" >&2
	exit 0
fi
echo "verified: not ready to build or install:" >&2
for m in "${miss[@]}"; do echo "  - $m" >&2; done
echo "  (to go ahead anyway: --force \"why\", which is logged)" >&2
exit 1
