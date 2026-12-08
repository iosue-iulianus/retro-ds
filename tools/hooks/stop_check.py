#!/usr/bin/env python3
"""Claude Code Stop hook: before a session stops, say so if a RetroDS
worktree THIS SESSION worked in has changes to src/ that haven't been
through the suite.

A worktree counts as this session's when the session's transcript has an
Edit, Write or Bash call naming its folder (other sessions' worktrees are
theirs to mind: the owner, Dec 8, 2026). For each of those with
scripts/verified.sh: src/ changed and not committed, or the last commit
changed src/ (against origin/retrods) in the last day and
build/verified/<commit> isn't there. Quiet while a suite run is going in
that worktree (its result isn't in yet). Says it once (exit 2: the session
goes on and reads the message); if the session stops again it's let go
(stop_hook_active), so it can't loop. Quiet when all is well.
"""
import glob
import json
import os
import re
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


WROTE = re.compile(r"git\s+(-C\s+\S+\s+)?(commit|add|merge|revert|rebase|cherry-pick|rm|mv|apply|am|restore|reset|checkout)\b|sed\s+-i|\.write\(|\bpatch\s|cat\s*>|tee\s")


def mine(names):
    """the worktrees (folder names) this session WROTE in: an Edit, Write or
    NotebookEdit of a file inside one, or a Bash command naming one that
    commits or edits files (git's writing verbs, sed -i, a script's
    .write(, cat > or tee). A session that only read there (cat, git log, a
    suite's --list) isn't its owner: another session's work in that
    worktree is that session's to mind."""
    found = set()
    path = data.get("transcript_path") or ""
    try:
        with open(os.path.expanduser(path), errors="replace") as f:
            for line in f:
                if '"tool_use"' not in line:
                    continue
                edit = any(t in line for t in ('"name":"Edit"', '"name":"Write"', '"name":"NotebookEdit"', '"name": "Edit"', '"name": "Write"'))
                bash = '"name":"Bash"' in line or '"name": "Bash"' in line
                if not edit and not (bash and WROTE.search(line)):
                    continue
                for n in names:
                    if n not in found and ("/" + n + "/" in line or "/" + n + '"' in line or "/" + n + " " in line or "/" + n + "\\n" in line):
                        found.add(n)
    except OSError:
        pass
    return found


def suite_running(wt):
    """a suite run (check-games.sh, regress.py, check_games.py) is going in this worktree"""
    for pid in os.listdir("/proc"):
        if not pid.isdigit():
            continue
        try:
            cmd = open("/proc/%s/cmdline" % pid, "rb").read().replace(b"\0", b" ").decode(errors="replace")
            if not any(k in cmd for k in ("regress.py", "check-games.sh", "check_games.py")):
                continue
            if os.path.realpath(os.readlink("/proc/%s/cwd" % pid)).startswith(os.path.realpath(wt)):
                return True
        except OSError:
            continue
    return False


todo = []
trees = [os.path.dirname(os.path.dirname(d)) for d in sorted(glob.glob(os.path.join(root, "*", "scripts", "verified.sh")))]
own = mine([os.path.basename(t) for t in trees]) if trees else set()
for wt in trees:
    name = os.path.basename(wt)
    if name not in own or suite_running(wt):
        continue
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
