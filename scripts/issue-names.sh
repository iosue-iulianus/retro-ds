#!/usr/bin/env bash
# Branch and worktree names for an issue (#44; the same rule as hakux-ds's
# tools/issue-names.sh): topic first, the issue's number last.
#   branch    <slug>-issue-<N>            e.g. ci-checks-issue-43
#   worktree  retrods-<slug>-issue-<N>    beside the repository
# Older worktrees (retrods-<topic>, gba-ds-<topic>) have no number and keep
# their names. Sourced by scripts/issue-start.sh and scripts/status.sh.
#   scripts/issue-names.sh test   its self-test

# a slug from an issue's title: lower case, words joined by -, the first four
issue_slug() {
  printf '%s\n' "$1" | tr 'A-Z' 'a-z' | sed -E 's/[^a-z0-9]+/-/g; s/^-+|-+$//g' | cut -d- -f1-4
}

issue_branch() { echo "$2-issue-$1"; }            # N SLUG
issue_worktree() { echo "retrods-$2-issue-$1"; }  # N SLUG (a folder name)

# the issue's number in a branch or worktree name; empty if none
issue_number() {
  local name=${1##*/}
  [[ $name =~ -issue-([0-9]+)$ ]] && echo "${BASH_REMATCH[1]}"
  return 0
}

# among names (one a line on stdin), the first that is issue N's
issue_find() {
  local n=$1 name
  while IFS= read -r name; do
    [ -n "$name" ] && [ "$(issue_number "$name")" = "$n" ] && { echo "$name"; return 0; }
  done
  return 1
}

issue_names_selftest() {
  local fails=0
  check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2', wanted '$3'"; fails=$((fails + 1)); fi; }
  check "slug" "$(issue_slug "CI: checks that always report, and no game data")" "ci-checks-that-always"
  check "slug of symbols" "$(issue_slug "  Work by issues: one issue (from hakux-ds)  ")" "work-by-issues-one"
  check "slug of a short title" "$(issue_slug "FF6")" "ff6"
  check "branch" "$(issue_branch 44 work-by-issues)" "work-by-issues-issue-44"
  check "worktree" "$(issue_worktree 44 work-by-issues)" "retrods-work-by-issues-issue-44"
  check "number of a branch" "$(issue_number ci-checks-issue-43)" "43"
  check "number of a worktree path" "$(issue_number /a/b/retrods-ci-checks-issue-43)" "43"
  check "no number" "$(issue_number gba-ds-ff6)" ""
  check "no number in the middle" "$(issue_number issue-12-thing)" ""
  check "find" "$(printf 'retrods\nretrods-a-issue-4\nretrods-b-issue-44\n' | issue_find 44)" "retrods-b-issue-44"
  check "find none" "$(printf 'retrods-a-issue-4\n' | issue_find 44 || echo none)" "none"
  [ "$fails" = 0 ] && echo "self-test: all passed" || { echo "self-test: $fails failed"; return 1; }
}

if [ "${BASH_SOURCE[0]}" = "$0" ]; then
  case ${1:-} in
    test) issue_names_selftest ;;
    *) echo "usage: scripts/issue-names.sh test (otherwise sourced)" >&2; exit 2 ;;
  esac
fi
