#!/usr/bin/env python3
"""Claude Code PreToolUse hook (Bash): no raw `adb install` and no Gradle
build outside RetroDS's scripts.

scripts/build-local.sh and scripts/install-duo.sh build and install a
commit (a clean tree), back the owner's states up and refuse while RetroDS
is in front. A raw command skips all of that. This reads the hook's JSON
on stdin; exit 2 with a message blocks the command, exit 0 lets it be.
Quiet and quick when there's nothing to say.
"""
import json
import re
import sys

try:
    data = json.load(sys.stdin)
except Exception:
    sys.exit(0)
if data.get("tool_name") != "Bash":
    sys.exit(0)
cmd = (data.get("tool_input") or {}).get("command", "")
# only RetroDS's worktrees (gba-ds, gba-ds-*, and retrods-*: the owner's
# naming since Dec 8, 2026; not retrods-site, the website): the session's
# folder is one, or the command goes into one; other projects' installs
# are theirs
TREES = r"gba-ds|retrods-(?!site)"
if not re.search(TREES, data.get("cwd") or "") and not re.search(TREES, cmd):
    sys.exit(0)
# (what the scripts themselves run doesn't come through here: only what's
# typed. Each command of the line by its first word, so a grep for "gradle"
# or a path with "install" in it isn't taken for one)
raw_install = raw_gradle = raw_android = False
for seg in re.split(r"\|\||&&|[;|\n(]", cmd):
    words = seg.split()
    while words and (re.match(r"^[A-Za-z_][A-Za-z0-9_]*=", words[0]) or words[0] in ("sudo", "time", "exec", "nohup", "then", "do", "else")):
        words = words[1:]
    if not words:
        continue
    prog = words[0].strip("\"'").split("/")[-1]
    if prog in ("adb", "adb.exe") and any(w in ("install", "install-multiple") for w in words[1:]):
        raw_install = True
    if prog == "pm" and "install" in words[1:]:
        raw_install = True
    if prog in ("gradle", "gradlew"):
        raw_gradle = True
    if prog == "build-android.sh":
        raw_android = True
if raw_install:
    print("Blocked: a raw adb install. Use scripts/install-duo.sh: it backs the owner's states up first and won't install "
          "while RetroDS is in front. It asks only for a clean tree.", file=sys.stderr)
    sys.exit(2)
if raw_gradle or raw_android:
    print("Blocked: an Android build outside scripts/build-local.sh. Use that: it builds as CI does, signed to install over "
          "the Duo's build. It asks only for a clean tree.", file=sys.stderr)
    sys.exit(2)
sys.exit(0)
