#!/usr/bin/env bash
# Whether a change needs a CI job: `apk` (android.yml) or `i18n` (i18n.yml).
# Both workflows run on every pull request, and their `changes` job asks
# this script; when the change can't affect the job, the job is skipped,
# and a skipped job counts as passing for retrods's required checks. So a
# docs-only pull request finishes in seconds and still merges.
# Prints `needed=true` or `needed=false` (for $GITHUB_OUTPUT), the reason
# on stderr. The same pattern as hakux-ds's ds/ci/build-needed.sh.
#
#   scripts/ci/needed.sh apk|i18n BASE [HEAD]   the files changed from BASE to HEAD
#   scripts/ci/needed.sh ci apk|i18n            in a workflow's `changes` job: its
#       self-test, then the verdict for the run's event ($EVENT, $BEFORE): by
#       hand, always; a pull request, its merge against retrods (the merge's
#       first parent, so check out with fetch-depth 2); a push, against the
#       commit before it, or always when there is none (a new branch)
#   scripts/ci/needed.sh test                   its self-test
set -euo pipefail

# apk: files never in the APK; anything else (android.yml itself included) builds.
# (LICENSE is in the APK: build-android.sh copies it.)
apk_skip='^(.*\.md|docs/.*|wiki/.*|\.github/ISSUE_TEMPLATE/.*|\.github/workflows/(checks|i18n|triage|wiki)\.yml|scripts/ci/(needed|no-game-data)\.sh|scripts/ci/game-data-allow\.txt|scripts/(issue-names|issue-start|status|pr-check)\.sh)$'

# i18n: only these files can change what it checks
i18n_need='^(assets/i18n/.*|src/.*|tools/i18n\.py|tools/test_i18n\.c|Makefile|\.github/workflows/i18n\.yml)$'

# the verdict for JOB over a list of paths, one a line
decide() {
  local job=$1 path n=0 hit
  while IFS= read -r path; do
    [ -z "$path" ] && continue
    n=$((n + 1))
    case $job in
      apk) [[ $path =~ $apk_skip ]] && hit=0 || hit=1 ;;
      i18n) [[ $path =~ $i18n_need ]] && hit=1 || hit=0 ;;
      *) echo "unknown job: $job" >&2; exit 2 ;;
    esac
    if [ "$hit" = 1 ]; then
      echo "$job: $path can affect it" >&2
      echo needed=true
      return
    fi
  done
  if [ "$n" = 0 ]; then
    echo "$job: no files changed" >&2
  else
    echo "$job skipped: $n files changed, none of them can affect it" >&2
  fi
  echo needed=false
}

selftest() {
  local fails=0 got
  want() {
    local job=$1 expect=$2; shift 2
    got=$(printf '%s\n' "$@" | decide "$job" 2>/dev/null)
    if [ "$got" = "needed=$expect" ]; then echo "ok   $job $expect: $*"; else echo "FAIL $job wanted $expect: $*"; fails=$((fails + 1)); fi
  }
  want apk false "README.md"
  want apk false "CLAUDE.md" "docs/games/final-fantasy-vi.md" "docs/media/yi-map.webp"
  want apk false "wiki/Philosophy.md"
  want apk false ".github/ISSUE_TEMPLATE/bug_report.yml" ".github/pull_request_template.md"
  want apk false ".github/workflows/checks.yml" "scripts/ci/no-game-data.sh" "scripts/ci/game-data-allow.txt"
  want apk false ".github/workflows/i18n.yml" ".github/workflows/triage.yml" ".github/workflows/wiki.yml"
  want apk false "scripts/issue-names.sh" "scripts/issue-start.sh" "scripts/status.sh" "scripts/pr-check.sh"
  want apk true ".github/workflows/android.yml"
  want apk true "README.md" "android/app/src/main/java/io/github/iosue_iulianus/retrods/RetroDsActivity.java"
  want apk true "src/game.c"
  want apk true "LICENSE"
  want apk true "scripts/build-android.sh"
  want apk true "assets/i18n/fr.po"
  want apk true "docs.md.c"
  want apk false
  want i18n true "src/ui.c"
  want i18n true "assets/i18n/retrods.pot"
  want i18n true "README.md" "Makefile"
  want i18n true "tools/i18n.py"
  want i18n true ".github/workflows/i18n.yml"
  want i18n false "README.md" "docs/I18N.md"
  want i18n false "android/app/build.gradle" "scripts/build-android.sh"
  want i18n false ".github/workflows/android.yml"
  want i18n false "tools/check_games.py"
  want i18n false
  [ "$fails" = 0 ] && echo "self-test: all passed" || { echo "self-test: $fails failed"; return 1; }
}

# the verdict for JOB in a CI run
ci() {
  local job=$1 base
  selftest > /dev/null
  case ${EVENT:-} in
    pull_request) base=HEAD^1 ;;
    push)
      if [ -n "${BEFORE:-}" ] && [ "$BEFORE" != 0000000000000000000000000000000000000000 ] \
         && git fetch -q --depth=1 origin "$BEFORE"; then
        base=$BEFORE
      else
        echo "$job: a push with no commit before it" >&2
        echo needed=true; return
      fi ;;
    *) echo "$job: run by hand (${EVENT:-no event})" >&2; echo needed=true; return ;;
  esac
  git diff --name-only "$base" HEAD | decide "$job"
}

case ${1:-} in
  test) selftest ;;
  ci) case ${2:-} in apk|i18n) ci "$2" ;; *) echo "usage: scripts/ci/needed.sh ci apk|i18n" >&2; exit 2 ;; esac ;;
  apk|i18n) [ -n "${2:-}" ] || { echo "usage: scripts/ci/needed.sh apk|i18n BASE [HEAD] | test" >&2; exit 2; }
    git diff --name-only "$2" "${3:-HEAD}" | decide "$1" ;;
  *) echo "usage: scripts/ci/needed.sh apk|i18n BASE [HEAD] | test" >&2; exit 2 ;;
esac
