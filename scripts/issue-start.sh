#!/usr/bin/env bash
# One issue, one session, one branch, one worktree (#44): makes the branch
# <slug>-issue-<N> from the latest origin/retrods and its worktree
# retrods-<slug>-issue-<N> beside the repository (scripts/issue-names.sh),
# with deps/ linked as in the others and the cores linked into build/host/
# as scripts/setup-host.sh does (the app, the harness and the suite read
# them there: ${RETRODS_CORES:-../cores}). Run again for an issue already
# started: prints its worktree (and makes any link missing there). Run from
# any checkout of the repository.
#   scripts/issue-start.sh N [slug]   (slug: a few words of the issue's title by default)
set -euo pipefail
repo_dir=$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)
repo_dir=$(dirname "$repo_dir")          # the main checkout (gba-ds/)
ws=$(dirname "$repo_dir")                # the workspace beside it
. "$(dirname "$0")/issue-names.sh"
gh_repo=iosue-iulianus/retro-ds
git=(git -C "$repo_dir")
n=${1:?usage: scripts/issue-start.sh ISSUE [slug]}
[[ $n =~ ^[0-9]+$ ]] || { echo "issue-start: $n is not an issue number" >&2; exit 2; }

cores=${RETRODS_CORES:-$ws/cores}
# deps/ and the cores, as in the other worktrees (made only where missing)
link_deps() {
  [ -e "$1/deps" ] || ln -s ../gba-ds/deps "$1/deps"
  mkdir -p "$1/build/host"
  [ -e "$1/build/host/bsnes_libretro.so" ] || ln -sf "$cores/bsnes/bsnes_libretro.so" "$1/build/host/bsnes_libretro.so"
  [ -e "$1/build/host/swanstation_libretro.so" ] ||
    ln -sf "$cores/swanstation/build-host/swanstation_libretro.so" "$1/build/host/swanstation_libretro.so"
  [ -e "$1/build/host/flycast_libretro.so" ] ||
    ln -sf "$cores/flycast/build-host/flycast_libretro.so" "$1/build/host/flycast_libretro.so"
  [ -e "$cores/bsnes/bsnes_libretro.so" ] || echo "issue-start: no cores in $cores yet: scripts/build-cores.sh from the main checkout" >&2
}

wt=$("${git[@]}" worktree list --porcelain | sed -n 's/^worktree //p' | issue_find "$n" || true)
if [ -n "$wt" ]; then
  link_deps "$wt"
  echo "issue #$n already started: $wt (branch $(git -C "$wt" rev-parse --abbrev-ref HEAD))"
  exit 0
fi
state=$(gh issue view "$n" -R "$gh_repo" --json state --jq .state)
[ "$state" = OPEN ] || { echo "issue-start: issue #$n is $state" >&2; exit 1; }

timeout 60 "${git[@]}" fetch -q origin retrods
existing=$("${git[@]}" for-each-ref --format='%(refname:short)' "refs/heads/*-issue-$n" | issue_find "$n" || true)
if [ -n "$existing" ]; then
  branch=$existing
  slug=${branch%-issue-$n}
  wt=$ws/$(issue_worktree "$n" "$slug")
  "${git[@]}" worktree add -q "$wt" "$branch"
else
  slug=${2:-$(issue_slug "$(gh issue view "$n" -R "$gh_repo" --json title --jq .title)")}
  branch=$(issue_branch "$n" "$slug")
  wt=$ws/$(issue_worktree "$n" "$slug")
  # --no-track: a bare `git push` must never aim at retrods
  "${git[@]}" worktree add -q --no-track -b "$branch" "$wt" origin/retrods
fi
link_deps "$wt"

cat <<EOT
issue #$n: branch $branch, worktree $wt
  cd $wt
  read:     gh issue view $n -R $gh_repo, then CLAUDE.md ("Work by issues")
  build:    scripts/build-local.sh, scripts/install-duo.sh   (the Duo)
  check:    scripts/pr-check.sh                              (before the pull request)
  publish:  git push -u origin $branch, then gh pr create --base retrods
  done:     git -C $repo_dir worktree remove $wt   (after the owner merges)
EOT
