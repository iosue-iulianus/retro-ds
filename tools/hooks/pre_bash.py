#!/usr/bin/env python3
"""Claude Code PreToolUse hook (Bash): no raw `adb install` and no Gradle
build outside RetroDS's scripts.

scripts/build-local.sh and scripts/install-duo.sh check that the suite has
passed on the commit, the tree is clean and the look notes are written
(scripts/verified.sh), back the owner's states up and refuse while RetroDS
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
# only RetroDS's worktrees (gba-ds, gba-ds-*): the session's folder is one,
# or the command goes into one; other projects' installs are theirs
if "/gba-ds" not in (data.get("cwd") or "") and not re.search(r"gba-ds", cmd):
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
    print("Blocked: a raw adb install. Use scripts/install-duo.sh (it checks the suite passed on this commit, backs the owner's "
          "states up and won't install while RetroDS is in front); --force \"reason\" there if it has to be now.", file=sys.stderr)
    sys.exit(2)
if raw_gradle or raw_android:
    print("Blocked: an Android build outside scripts/build-local.sh. Use that (it checks the suite passed on this commit, the tree "
          "is clean and the look notes are written; --force \"reason\" to go ahead anyway, logged).", file=sys.stderr)
    sys.exit(2)
sys.exit(0)
