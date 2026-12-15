#!/usr/bin/env bash
# RetroDS's state now, read live (nothing here is written by hand; #44): the
# main checkout against GitHub, every worktree with its branch and pull
# request, the heavy run's last result on retrods (scripts/heavy-run.sh,
# #147), the build on the Duo and the last one installed from here, the
# project board's cards in Next, In progress, Waiting on Duo and In review
# (RetroDS's, which include the workspace's; --all for every product), the
# latest release. Where a session starts, with an issue. Run from any
# checkout of the repository.
#   scripts/status.sh [--all]
set -uo pipefail
repo_dir=$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")
ws=$(dirname "$repo_dir")
gh_repo=iosue-iulianus/retro-ds
ADB=${ADB:-/mnt/c/ProgramData/chocolatey/bin/adb.exe}
git=(git -C "$repo_dir")
board_owner=iosue-iulianus board_num=1 product=RetroDS
[ "${1:-}" = --all ] && product=

echo "== The main checkout (${repo_dir#$ws/}/)"
timeout 30 "${git[@]}" fetch -q origin 2>/dev/null || echo "(fetch failed: comparing with the last fetched origin)"
branch=$("${git[@]}" rev-parse --abbrev-ref HEAD)
echo "branch $branch at $("${git[@]}" log -1 --format='%h %s (%cr)')"
read -r ahead behind < <("${git[@]}" rev-list --left-right --count HEAD...origin/retrods)
echo "against origin/retrods: $ahead ahead, $behind behind$( [ "$behind" -gt 0 ] && echo " (git -C ${repo_dir#$ws/} pull --ff-only)")"
echo "origin/retrods: $("${git[@]}" log -1 --format='%h %s (%cr)' origin/retrods)"

echo
echo "== Worktrees (scripts/issue-start.sh N makes one)"
prs=$(gh pr list -R "$gh_repo" --state all --limit 100 --json number,state,headRefName \
  --jq '.[] | "\(.headRefName) #\(.number) \(.state)"' 2>/dev/null)
while read -r wt; do
  [ "$wt" = "$repo_dir" ] && continue
  b=$(git -C "$wt" rev-parse --abbrev-ref HEAD 2>/dev/null) || { echo "  ${wt#$ws/}: missing (git worktree prune)"; continue; }
  read -r ahead behind < <(git -C "$wt" rev-list --left-right --count HEAD...origin/retrods)
  if git -C "$wt" rev-parse -q --verify "origin/$b" >/dev/null; then
    read -r unpushed _ < <(git -C "$wt" rev-list --left-right --count "HEAD...origin/$b")
    pushed="pushed$( [ "$unpushed" -gt 0 ] && echo ", $unpushed not pushed")"
  else
    pushed="not pushed"
  fi
  pr=$(echo "$prs" | awk -v b="$b" '$1 == b {print "PR " $2 " " $3; exit}')
  changed=$(git -C "$wt" status --porcelain --untracked-files=no | wc -l)
  echo "  ${wt#$ws/}: $b, $ahead commits not in retrods ($behind behind), $pushed${pr:+, $pr}$( [ "$changed" -gt 0 ] && echo ", $changed files changed")"
done < <("${git[@]}" worktree list --porcelain | sed -n 's/^worktree //p')
echo "open pull requests:"
open=$(gh pr list -R "$gh_repo" --json number,title,headRefName --jq '.[] | "  #\(.number) \(.title) (\(.headRefName))"' 2>/dev/null)
echo "${open:-  none}"

echo
echo "== The heavy run (retrods after each merge: scripts/heavy-run.sh, #147)"
"$(dirname "$0")/heavy-run.sh" status 2>/dev/null || echo "(scripts/heavy-run.sh status failed)"

echo
echo "== The Duo"
last=$(tail -n 1 "$ws/duo-installs.log" 2>/dev/null)
echo "last install from here: ${last:-none recorded (scripts/install-duo.sh writes ../duo-installs.log)}"
serial=${RETRODS_DUO:-$(timeout 5 "$ADB" devices 2>/dev/null | tr -d '\r' | awk 'NR > 1 && $2 == "device" { print $1; exit }')}
if [ -n "$serial" ]; then
  timeout 5 "$ADB" -s "$serial" shell dumpsys package io.github.iosue_iulianus.retrods 2>/dev/null | tr -d '\r' |
    grep -E -m3 'versionName|versionCode|lastUpdateTime' | sed 's/^ */  /'
  timeout 5 "$ADB" -s "$serial" shell 'dumpsys activity activities | grep -E "ResumedActivity:"' 2>/dev/null |
    grep -q RetroDsActivity && echo "  RetroDS is in front: the owner may be playing"
else
  echo "  not connected (adb; the wireless debugging port changes)"
fi

echo
echo "== The board (project $board_num, \"RetroDS + hakuX DS\"$( [ -n "$product" ] && echo ", $product cards; --all for every product"))"
if items=$(timeout 30 gh project item-list "$board_num" --owner "$board_owner" --format json --limit 500 2>/dev/null); then
  for col in Next "In progress" "Waiting on Duo" "In review"; do
    echo "$col:"
    n=$(echo "$items" | jq -r --arg col "$col" --arg prod "$product" '
      .items[] | select(.status == $col and ($prod == "" or .product == $prod)) |
      "  " + (if .content.type == "DraftIssue" then "draft"
              else "\(.content.repository | split("/")[1]) #\(.content.number)" end)
      + " " + .title + (if $prod == "" then " (\(.product // "no product"))" else "" end)')
    echo "${n:-  none}"
  done
else
  echo "(could not read the board: gh project item-list failed; it needs the project scope, gh auth refresh -s project)"
fi
echo "open issues: $(gh issue list -R "$gh_repo" --state open --limit 300 --json number --jq length 2>/dev/null || echo "?") (gh issue list -R $gh_repo)"

echo
echo "== Latest release"
gh release list -R "$gh_repo" --limit 1 2>/dev/null || echo "(gh failed)"

echo
echo "== Notes beside the repository"
echo "findings: ${ws}/findings.md (read the sections an issue points at)"
h=$(cd "$ws" && ls handoff-*.md 2>/dev/null)
[ -n "$h" ] && echo "older handoffs still open (no new ones): $(echo $h)"
exit 0
