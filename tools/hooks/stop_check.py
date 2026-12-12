#!/usr/bin/env python3
"""Claude Code Stop hook: before a session stops, say so if a RetroDS
worktree THIS SESSION worked in has changes to src/ that haven't been
through the suite.

A worktree counts as this session's when the session WROTE there (other
sessions' worktrees are theirs to mind: the owner, Dec 8, 2026): its
transcript has an Edit, Write or NotebookEdit of a file inside it, or a
Bash command that writes inside it. What a Bash command writes is judged
by where each write goes, not by the names in its text (a handoff file
that mentions a worktree, written beside the repos, isn't a write in that
worktree; `git log` or `cat` there isn't either): see bash_writes.

For each of those with scripts/verified.sh: src/ changed and not
committed, or the last commit changed src/ (against origin/retrods) in the
last day and the suite hasn't passed on it (no build/verified/<commit>
there or in another worktree of the repository, and none carried forward:
tools/regress.py --carry-stamp). Quiet while a suite run is going in that
worktree (its result isn't in yet). Says it once (exit 2: the session
goes on and reads the message); if the session stops again it's let go
(stop_hook_active), so it can't loop. Quiet when all is well.

    stop_check.py --self-test    checks the judging of "wrote there"
"""
import glob
import json
import os
import re
import shlex
import subprocess
import sys
import time

ROOT = os.environ.get("RETRODS_PROJECTS") or os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))

# git's verbs that change a worktree's files, index or history
GIT_WRITES = {"commit", "add", "merge", "revert", "rebase", "cherry-pick", "rm", "mv", "apply", "am", "restore", "reset", "checkout", "switch", "stash", "pull", "clean"}
# commands whose every file argument is written, and ones whose last is
ALL_ARGS = {"rm", "rmdir", "mkdir", "touch", "chmod", "truncate", "tee"}
LAST_ARG = {"cp", "mv", "ln", "install", "rsync"}
SCRIPT_WRITES = re.compile(r"\.write\(|open\([^)\n]*,\s*['\"][wax]b?\+?['\"]|\.save\(|shutil\.(copy\w*|move|rmtree)\(|os\.(remove|rename|unlink|makedirs|replace)\(|write_text\(|write_bytes\(|\.to_csv\(|json\.dump\(")
INTERPRETERS = {"python3", "python", "bash", "sh", "node", "perl", "ruby"}


def git(d, *a):
    r = subprocess.run(["git", "-C", d] + list(a), capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else ""


def split_segments(line):
    """a shell line as its simple commands (cut at && || ; | and & outside quotes)"""
    out, cur, q, i = [], "", "", 0
    while i < len(line):
        c = line[i]
        if q:
            cur += c
            if c == "\\" and q == '"' and i + 1 < len(line):
                cur += line[i + 1]
                i += 1
            elif c == q:
                q = ""
        elif c in "'\"":
            q = c
            cur += c
        elif c == "\\" and i + 1 < len(line):
            cur += c + line[i + 1]
            i += 1
        elif line.startswith("&&", i) or line.startswith("||", i):
            out.append(cur)
            cur = ""
            i += 1
        elif c in ";|" or (c == "&" and not (cur.endswith(">") or line.startswith("&>", i) or (i + 1 < len(line) and line[i + 1] == ">"))):
            out.append(cur)
            cur = ""
        else:
            cur += c
        i += 1
    out.append(cur)
    return [s.strip() for s in out if s.strip()]


def script_targets(script):
    """the paths an inline script (a heredoc given to python, -c '...')
    writes: the literals in its writing calls, a variable's literal where
    the call names a variable; every path-like literal if a write can't be
    traced to one. None if it writes nothing"""
    if not SCRIPT_WRITES.search(script):
        return None
    lit = r"""['"]([^'"\n]+)['"]"""
    assigned = {}
    for m in re.finditer(r"\b([A-Za-z_]\w*)\s*=\s*" + lit, script):
        assigned.setdefault(m.group(1), []).append(m.group(2))
    targets, untraced = [], False
    for m in re.finditer(r"(?:open|\.save|write_text|write_bytes|shutil\.\w+|os\.\w+|\.to_csv)\(\s*([^,)\n]+)", script):
        arg = m.group(1).strip()
        whole = script[m.start():script.find("\n", m.start()) if "\n" in script[m.start():] else len(script)]
        if m.group(0).startswith("open") and not re.search(r",\s*['\"][wax]", whole):
            continue  # (open for reading)
        l = re.fullmatch(lit, arg)
        if l:
            targets.append(l.group(1))
        elif arg in assigned:
            targets += assigned[arg]
        else:
            untraced = True
    if untraced or not targets:
        targets += [m.group(1) for m in re.finditer(lit, script) if "/" in m.group(1) or re.search(r"\.\w{1,5}$", m.group(1))]
    return targets


def bash_writes(command, cwd):
    """the paths (absolute, as far as they can be told) a Bash command
    writes to: redirections, git's writing verbs (-C's folder, else where
    the command is by then: its cd's are followed from cwd), sed -i, tee,
    cp, mv, rm and the like, and inline scripts that write (script_targets)"""
    cur = cwd or ROOT
    targets = []

    def put(p):
        if p and not p.startswith(("/dev/", "&")) and p != "-":
            targets.append(os.path.normpath(os.path.join(cur, os.path.expanduser(p))))

    lines = command.split("\n")
    i = 0
    while i < len(lines):
        line = lines[i]
        i += 1
        body = None
        h = re.search(r"<<-?\s*(['\"]?)(\w+)\1", line)
        if h:
            got = []
            while i < len(lines) and lines[i].strip() != h.group(2):
                got.append(lines[i])
                i += 1
            i += 1
            body = "\n".join(got)
            line = line[:h.start()] + line[h.end():]
        segs = split_segments(line)
        for k, seg in enumerate(segs):
            try:
                tok = shlex.split(seg)
            except ValueError:
                tok = seg.split()
            while tok and (re.fullmatch(r"[A-Za-z_]\w*=.*", tok[0]) or tok[0] in ("(", "{", "then", "do", "else", "sudo", "time", "exec", "!")):
                tok = tok[1:]
            if not tok:
                continue
            tok[0] = tok[0].lstrip("(")
            # redirections: > file, >> file, 2> file, >file
            rest = []
            j = 0
            while j < len(tok):
                m = re.fullmatch(r"(\d*|&)>{1,2}\|?(.*)", tok[j])
                if m:
                    if m.group(2):
                        put(m.group(2))
                    elif j + 1 < len(tok):
                        j += 1
                        put(tok[j])
                else:
                    rest.append(tok[j])
                j += 1
            tok = rest
            if not tok:
                continue
            cmd = os.path.basename(tok[0])
            args = [t for t in tok[1:] if not t.startswith("-")]
            if cmd == "cd" and len(tok) > 1:
                cur = os.path.normpath(os.path.join(cur, os.path.expanduser(tok[1])))
            elif cmd == "git":
                where, j = cur, 1
                while j < len(tok) and tok[j].startswith("-"):
                    if tok[j] == "-C" and j + 1 < len(tok):
                        where = os.path.normpath(os.path.join(cur, tok[j + 1]))
                        j += 1
                    elif tok[j] == "-c":
                        j += 1
                    j += 1
                if j < len(tok) and tok[j] in GIT_WRITES:
                    targets.append(os.path.join(where, ".git-write"))
            elif cmd == "sed" and any(re.match(r"-[a-zA-Z]*i|--in-place", t) for t in tok[1:]):
                for a in args[1:]:
                    put(a)
            elif cmd in ALL_ARGS:
                for a in args:
                    put(a)
            elif cmd in LAST_ARG and args:
                put(args[-1])
            elif cmd == "patch":
                put("patched")
            elif cmd in INTERPRETERS:
                script = body if body is not None and k == len(segs) - 1 else None
                if "-c" in tok[1:] and tok.index("-c") + 1 < len(tok):
                    script = tok[tok.index("-c") + 1]
                got = script_targets(script) if script else None
                for a in got or []:
                    put(a)
    return targets


def inside(path, root, name):
    d = os.path.join(root, name)
    return path == d or path.startswith(d + os.sep)


def wrote_in(line, names, root=ROOT):
    """the worktrees (folder names under root) one transcript line writes in"""
    found = set()
    if '"tool_use"' not in line:
        return found
    try:
        entry = json.loads(line)
    except ValueError:
        return found
    content = (entry.get("message") or {}).get("content")
    if not isinstance(content, list):
        return found
    for b in content:
        if not isinstance(b, dict) or b.get("type") != "tool_use":
            continue
        inp = b.get("input") or {}
        paths = []
        if b.get("name") in ("Edit", "Write", "NotebookEdit"):
            paths = [os.path.normpath(inp.get("file_path") or inp.get("notebook_path") or "")]
        elif b.get("name") == "Bash":
            paths = bash_writes(inp.get("command") or "", entry.get("cwd") or root)
        for p in paths:
            for n in names:
                if inside(p, root, n):
                    found.add(n)
    return found


def mine(path, names, root=ROOT):
    """the worktrees this session's transcript wrote in"""
    found = set()
    try:
        with open(os.path.expanduser(path), errors="replace") as f:
            for line in f:
                found |= wrote_in(line, names, root)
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


def passed(wt, head, trees):
    """the suite passed on this commit: its stamp here, or carried forward or
    found in another worktree by the suite's own rule (tools/regress.py
    --carry-stamp, where the worktree has it), or, for a worktree whose
    tools are older, the same commit's stamp in any of the others"""
    if os.path.exists(os.path.join(wt, "build", "verified", head)):
        return True
    try:
        if subprocess.run([sys.executable, os.path.join(wt, "tools", "regress.py"), "--carry-stamp"], cwd=wt, capture_output=True, timeout=30).returncode == 0 \
                and os.path.exists(os.path.join(wt, "build", "verified", head)):
            return True
    except (OSError, subprocess.SubprocessError):
        pass
    return any(os.path.exists(os.path.join(t, "build", "verified", head)) for t in trees)


def self_test():
    root = "/p"
    names = ["gba-ds-ff6", "gba-ds-tools"]

    def entry(cwd, *blocks):
        return json.dumps({"type": "assistant", "cwd": cwd, "message": {"content": [{"type": "tool_use", "name": n, "input": i} for n, i in blocks]}})

    def bash(cwd, command):
        return entry(cwd, ("Bash", {"command": command}))

    cases = [
        ("an Edit inside the worktree", entry("/p", ("Edit", {"file_path": "/p/gba-ds-ff6/src/ff6.c", "old_string": "a", "new_string": "b"})), {"gba-ds-ff6"}),
        ("a handoff beside the repos whose text names the worktree",
         entry("/p", ("Write", {"file_path": "/p/handoff-ff6-review.md", "content": "Worktree /p/gba-ds-ff6/ on branch ff6: read /p/gba-ds-tools/CLAUDE.md"})), set()),
        ("git log and cat there", bash("/p", "cd /p/gba-ds-ff6 && git log --oneline -3 && cat docs/games/final-fantasy-vi.md | head"), set()),
        ("git -C status and diff", bash("/p", "git -C gba-ds-ff6 status -sb; git -C /p/gba-ds-tools diff --stat"), set()),
        ("a grep for the word merge", bash("/p/gba-ds-ff6", "grep -rn 'git merge' docs | head; git log --grep='git commit' -3"), set()),
        ("sed -i in the memory folder, the line naming a worktree",
         bash("/p", "cd /home/x/memory/ && echo 'see /p/gba-ds-tools/ notes' >> re-tooling.md && sed -i 's|a|b|' re-tooling.md"), set()),
        ("a commit in one worktree, a read in the other", bash("/p", "cd /p/gba-ds-tools && git add -A && git commit -q -m x && cat /p/gba-ds-ff6/VERSION"), {"gba-ds-tools"}),
        ("a script written to /tmp, then files of the worktree listed", bash("/p", "cat > /tmp/x.py <<'EOF'\nopen('/tmp/out','w').write('1')\nEOF\ncd gba-ds-ff6 && ls tools/ && sed -n 1,80p tools/ff6_cases.py"), set()),
        ("a python heredoc that writes a file beside the repos, then reads in the worktree",
         bash("/p", "python3 - <<'EOF'\np='ff6-cover-progress.md'\ns=open(p).read()\nopen(p,'w').write(s)\nEOF\ncd gba-ds-ff6 && ls ../test-data | head"), set()),
        ("a python heredoc that writes a file of the worktree", bash("/p/gba-ds-tools", "python3 - <<'EOF'\np='tools/regress.py'\ns=open(p).read()\nopen(p,'w').write(s)\nEOF"), {"gba-ds-tools"}),
        ("a picture saved outside from inside the worktree", bash("/p/gba-ds-tools", "python3 - <<'EOF'\nfrom PIL import Image\nim=Image.open('build/x.png')\nim.save('../test-data/sheet.png')\nEOF"), set()),
        ("git merge with cd", bash("/p", "cd /p/gba-ds-ff6 && git status -sb | head && git merge --ff-only toolchain 2>&1 | tail -3"), {"gba-ds-ff6"}),
        ("git -C commit", bash("/p", "git -C gba-ds-ff6 commit -q -F /tmp/msg"), {"gba-ds-ff6"}),
        ("a redirect into the worktree", bash("/p/gba-ds-ff6", "echo x > build/look-notes.md"), {"gba-ds-ff6"}),
        ("a redirect to /tmp and 2>/dev/null from the worktree", bash("/p/gba-ds-ff6", "scripts/check-games.sh > /tmp/out.txt 2>&1; ls x 2>/dev/null"), set()),
        ("cp into the worktree", bash("/p", "cp .claude/hooks/stop_check.py gba-ds-tools/tools/hooks/stop_check.py"), {"gba-ds-tools"}),
        ("cp out of the worktree", bash("/p/gba-ds-tools", "cp dist/x.apk /p/showcase/"), set()),
        ("sed -i on a file of the worktree", bash("/p/gba-ds-ff6", "sed -i 's/a/b/' src/ff6.c"), {"gba-ds-ff6"}),
        ("two tool calls in one message: a commit here, a Read there",
         entry("/p", ("Bash", {"command": "cd gba-ds-tools && git commit -q -m x"}), ("Read", {"file_path": "/p/gba-ds-ff6/src/ff6.c"})), {"gba-ds-tools"}),
        ("a tool result that quotes a command", json.dumps({"type": "user", "message": {"content": [{"type": "tool_result", "tool_use_id": "t", "content": "git -C /p/gba-ds-ff6 commit"}]}}), set()),
    ]
    wrong = []
    for what, line, want in cases:
        got = wrote_in(line, names, root)
        if got != want:
            wrong.append("%s: %s, not %s" % (what, sorted(got), sorted(want)))
    print("stop hook self-test: wrote there, %d cases, %s" % (len(cases), "ok" if not wrong else "WRONG: " + "; ".join(wrong)))
    return 1 if wrong else 0


def main():
    if "--self-test" in sys.argv[1:]:
        return self_test()
    try:
        data = json.load(sys.stdin)
    except Exception:
        data = {}
    if data.get("stop_hook_active"):
        return 0
    todo = []
    trees = [os.path.dirname(os.path.dirname(d)) for d in sorted(glob.glob(os.path.join(ROOT, "*", "scripts", "verified.sh")))]
    own = mine(data.get("transcript_path") or "", [os.path.basename(t) for t in trees]) if trees else set()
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
        if passed(wt, head, trees):
            continue
        if git(wt, "diff", "--name-only", "origin/retrods", "HEAD", "--", "src/"):
            todo.append("%s: %s changed src/ and the suite hasn't passed on it" % (name, head[:10]))
    if todo:
        print("Before stopping: " + "; ".join(todo) + ". Run scripts/pr-check.sh --quick there (a few minutes, enough for a Duo build), or scripts/pr-check.sh if the pull "
              "request is next (its suite run leaves the stamp: one run, not two), look at the pictures (build/look-notes.md), or say in your "
              "last message why it wasn't run.", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
