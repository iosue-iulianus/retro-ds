#!/usr/bin/env bash
# The heavy run on retrods (#147): scripts/pr-check.sh --full (every case
# with the whole soaks under the sanitizers, the theme check in all 14
# combinations, the desktop Android build) in the main checkout, after a
# merge. Nobody waits on it: it's started and left, at low priority, on
# half the threads, and takes no turn among the pull requests' checks (it
# stands still while one runs, so its time limits are four times as long).
# Its result is kept where scripts/status.sh and scripts/pr-check.sh read
# it: the main checkout's build/heavy-run/.
#
#   scripts/heavy-run.sh           start it on the main checkout's commit and
#                                  return (the workspace's /retrods-merge does,
#                                  once the merge is pulled)
#   scripts/heavy-run.sh status    the last result, and a run in progress
#   scripts/heavy-run.sh failed    the last result's failing cases, one a line
#                                  (nothing when it passed or never ran)
#   scripts/heavy-run.sh --run     the run itself, in the foreground
#
# Merges close together share one run on the newest commit: starting it
# while one is going stops that one (its tree has just been pulled from
# under it) and starts again; a run that ends on a commit other than the
# one it started on runs again rather than keep a result of neither.
#
# A failure is said by status (and so by scripts/status.sh and
# /retrods-status); filing it stays with a session or the coordinator. A
# case that fails here doesn't fail a branch's check: pr-check.sh reports
# it as "fails on retrods too". The heavy run excuses none of its own (#210):
# any failing case is FAILED, however long it has failed. It links the cores
# into its checkout first, and stops when one isn't built (pr-check.sh --full).
#
# RETRODS_HEAVY_TREE: another checkout to run in and keep the result in
# (for trying the script from a branch's worktree).
set -uo pipefail
main=$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")
tree=${RETRODS_HEAVY_TREE:-$main}
dir=$tree/build/heavy-run
res=$dir/result.txt running=$dir/running log=$dir/log.txt

field() { sed -n "s/^$1: //p" "$res" 2>/dev/null | head -n 1; }
# the last result: passed or FAILED (one with failing cases is never
# "passed", whatever it says: those kept before #210 could)
verdict() { if [ "$(field result)" = passed ] && [ -z "$(field cases)" ]; then echo passed; else echo FAILED; fi; }
# the run in progress, if its process is still there: "pid commit started"
alive() {
  local pid
  [ -f "$running" ] || return 1
  read -r pid _ < "$running"
  [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null && cat "$running"
}

case ${1:-start} in
status)
  now=$(alive) || now=""
  if [ -n "$now" ]; then
    read -r _ c since <<< "$now"
    echo "running on ${c:0:8} since $since (low priority, in the background; $log)"
  fi
  if [ ! -f "$res" ]; then
    [ -n "${now:-}" ] || echo "no result yet (scripts/heavy-run.sh starts it; /retrods-merge does after a merge)"
    exit 0
  fi
  c=$(field commit)
  head=$(git -C "$tree" rev-parse HEAD 2>/dev/null)
  at="${c:0:8} ($(field when), $(field time))"
  [ "$c" = "$head" ] || at="$at; $(basename "$tree") is now at ${head:0:8}, not run yet"
  if [ "$(verdict)" = passed ]; then
    echo "passed on $at"
  else
    echo "FAILED on $at"
    fc=$(field cases)
    [ -z "$fc" ] || echo "  cases: $fc"
    ff=$(field failed)
    [ -z "$ff" ] || echo "  $ff"
    echo "  the log: $(field log). To file: a session or the coordinator."
  fi
  ;;
failed)
  field cases | tr ' ' '\n' | sed '/^$/d'
  exit 0
  ;;
start)
  mkdir -p "$dir"
  if now=$(alive); then
    read -r pid c _ <<< "$now"
    echo "heavy run: one is going on ${c:0:8}; stopping it and starting again on the newest commit"
    kill -TERM -- "-$pid" 2>/dev/null
    for _ in 1 2 3 4 5 6 7 8 9 10; do kill -0 "$pid" 2>/dev/null || break; sleep 0.5; done
    kill -KILL -- "-$pid" 2>/dev/null
  fi
  rm -f "$running"
  # (a session of its own, so it outlives the shell and the session that started it; its group is its pid)
  RETRODS_HEAVY_TREE=$tree setsid nohup "$0" --run > /dev/null 2>&1 < /dev/null &
  echo "heavy run: started on $(git -C "$tree" rev-parse --short HEAD) in $(basename "$tree"), in the background (scripts/heavy-run.sh status)"
  ;;
--run)
  mkdir -p "$dir"
  cd "$tree" || exit 1
  half=$(( $(nproc) / 2 )); [ "$half" -ge 1 ] || half=1
  while :; do
    commit=$(git rev-parse HEAD)
    echo "$$ $commit $(date '+%H:%M')" > "$running"
    t0=$(date +%s)
    RETRODS_TIMEOUT_SCALE=4 nice -n 19 scripts/pr-check.sh --full --jobs "$half" > "$log.new" 2>&1
    rc=$?
    # (pulled from under the run: its result is of neither commit; again, on the new one)
    [ "$(git rev-parse HEAD)" = "$commit" ] || continue
    secs=$(( $(date +%s) - t0 ))
    mv "$log.new" "$log"
    {
      echo "commit: $commit"
      echo "when: $(date '+%Y-%m-%d %H:%M')"
      echo "time: $(( secs / 60 )) min"
      echo "result: $([ "$rc" = 0 ] && echo passed || echo FAILED)"
      echo "cases: $(awk '$1 == "FAIL" { print $2 }' "$log" | sort -u | tr '\n' ' ' | sed 's/ $//')"
      echo "failed: $(grep -m1 '^FAILED: ' "$log" || echo "")"
      echo "host: $(grep -m1 '^Host: ' "$log" || echo "")"
      echo "log: $log"
    } > "$res.new"
    mv "$res.new" "$res"
    rm -f "$running"
    exit "$rc"
  done
  ;;
*)
  echo "usage: scripts/heavy-run.sh [status | failed | --run]" >&2
  exit 2
  ;;
esac
