#!/usr/bin/env python3
"""Claude Code Stop hook: before a session stops, say so if a RetroDS
worktree has changes to src/ that haven't been through the suite.

Looks at each worktree beside this folder's parent that has
scripts/verified.sh: src/ changed and not committed, or the last commit
changed src/ (against origin/retrods) in the last day and
build/verified/<commit> isn't there. Says it once (exit 2: the session
goes on and reads the message); if the session stops again it's let go
(stop_hook_active), so it can't loop. Quiet when all is well.
"""
import glob
import json
import os
import subprocess
import sys
import time

try:
    data = json.load(sys.stdin)
except Exception:
    data = {}
if data.get("stop_hook_active"):
    sys.exit(0)
root = os.environ.get("RETRODS_PROJECTS") or os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))


def git(d, *a):
    r = subprocess.run(["git", "-C", d] + list(a), capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else ""


todo = []
for d in sorted(glob.glob(os.path.join(root, "*", "scripts", "verified.sh"))):
    wt = os.path.dirname(os.path.dirname(d))
    name = os.path.basename(wt)
    if git(wt, "status", "--porcelain", "--", "src/"):
        todo.append("%s: src/ has uncommitted changes that the suite hasn't run on" % name)
        continue
    head = git(wt, "rev-parse", "HEAD")
    when = git(wt, "log", "-1", "--format=%ct", "--", "src/")
    if not head or not when or time.time() - int(when) > 86400:
        continue
    if os.path.exists(os.path.join(wt, "build", "verified", head)):
        continue
    if git(wt, "diff", "--name-only", "origin/retrods", "HEAD", "--", "src/"):
        todo.append("%s: %s changed src/ and the suite hasn't passed on it" % (name, head[:10]))
if todo:
    print("Before stopping: " + "; ".join(todo) + ". Run scripts/check-games.sh --changed there (and look at the pictures, "
          "build/look-notes.md), or say in your last message why it wasn't run.", file=sys.stderr)
    sys.exit(2)
sys.exit(0)
