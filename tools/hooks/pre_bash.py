#!/usr/bin/env python3
"""Claude Code PreToolUse hook (Bash): no raw `adb install` and no Gradle
build outside RetroDS's scripts.

scripts/build-local.sh and scripts/install-duo.sh build and install a
commit (a clean tree), back the owner's states up and refuse while RetroDS
is in front. A raw command skips all of that. This reads the hook's JSON
on stdin; exit 2 with a message blocks the command, exit 0 lets it be.
Quiet and quick when there's nothing to say.

    pre_bash.py --self-test    checks what counts as a raw command
"""
import json
import re
import sys

# only RetroDS's worktrees (gba-ds, gba-ds-*, and retrods-*: the owner's
# naming since Dec 8, 2026; not retrods-site, the website): the session's
# folder is one, or the command goes into one; other projects' installs
# are theirs
TREES = r"gba-ds|retrods-(?!site)"
# and the workspace they're in, where sessions start: an install typed in its
# own folder goes past the backup the same (#211). Only an install: its archive
# holds other projects' builds
WORKSPACE = r"/snes-ds/?$"
SHELLS = ("bash", "sh", "zsh", "dash", "eval", "wsl", "wsl.exe")
SKIP = ("sudo", "time", "exec", "nohup", "then", "do", "else", "env")


def commands(line):
    """the commands of a shell line, each a list of words with their quotes
    taken off: split at ; | || && newline and ( only OUTSIDE quotes (a
    pattern like 'gradle|adb' in a process listing was split at its | and
    its second half read as a command, #147)"""
    out, words, word, quote, i, had = [], [], "", None, 0, False

    def end_word():
        nonlocal word, had
        if word or had:
            words.append(word)
        word, had = "", False

    def end_command():
        nonlocal words
        end_word()
        if words:
            out.append(words)
        words = []

    while i < len(line):
        c = line[i]
        if quote:
            if c == quote:
                quote = None
            elif c == "\\" and quote == '"' and i + 1 < len(line):
                i += 1
                word += line[i]
            else:
                word += c
        elif c in "\"'":
            quote, had = c, True
        elif c == "\\" and i + 1 < len(line):
            i += 1
            if line[i] != "\n":
                word += line[i]
        elif c in ";|&\n(":
            if c == "&" and line[i + 1:i + 2] != "&" and (line[i - 1:i] == ">" or line[i + 1:i + 2] == ">"):
                word += c   # (2>&1, &>file: a redirect, not an end)
            else:
                end_command()
        elif c in " \t":
            end_word()
        else:
            word += c
        i += 1
    end_command()
    return out


def raw(line, depth=0):
    """(a raw install, a raw Gradle build, a raw build-android.sh) in a
    shell line. Each command by its first word, so a grep for "gradle" or a
    path with "install" in it isn't taken for one; a shell given a command
    as text (bash -c "...") is read into."""
    install = gradle = android = False
    for words in commands(line):
        while words and (re.match(r"^[A-Za-z_][A-Za-z0-9_]*=", words[0]) or words[0] in SKIP):
            words = words[1:]
        if not words:
            continue
        prog = words[0].split("/")[-1]
        if prog in ("adb", "adb.exe") and any(w in ("install", "install-multiple") for w in words[1:]):
            install = True
        if prog == "pm" and "install" in words[1:]:
            install = True
        if prog in ("gradle", "gradlew"):
            gradle = True
        if prog == "build-android.sh":
            android = True
        if prog in SHELLS and depth < 3:
            for w in words[1:]:
                if " " in w:
                    a, b, c = raw(w, depth + 1)
                    install, gradle, android = install or a, gradle or b, android or c
    return install, gradle, android


def judge(cwd, line):
    """what a command typed in the folder cwd is blocked as: "install", "build" or "" """
    ours = re.search(TREES, cwd) or re.search(TREES, line)
    if not ours and not re.search(WORKSPACE, cwd):
        return ""
    install, gradle, android = raw(line)
    return "install" if install else "build" if ours and (gradle or android) else ""


def self_test():
    cases = [
        ("adb install -r x.apk", (True, False, False)),
        ("cd ../retrods-x && /mnt/c/x/adb.exe -s 1 install -r x.apk", (True, False, False)),
        ("ADB=x adb.exe shell pm install /data/x.apk; echo done", (True, False, False)),
        ("adb shell 'pm install /data/x.apk'", (False, False, False)),   # (the Duo's own shell: not read into)
        ("bash -c \"cd x && adb install y.apk\"", (True, False, False)),
        ("cd android && ./gradlew assembleRelease", (False, True, False)),
        ("gradle build 2>&1 | tail", (False, True, False)),
        ("scripts/build-android.sh", (False, False, True)),
        ("scripts/build-local.sh && scripts/install-duo.sh", (False, False, False)),
        # a pattern with | inside quotes is one word of pgrep's, not a command
        ("pgrep -af 'regress.py|gradle|adb install'", (False, False, False)),
        ("ps aux | grep -E \"gradle|gradlew\" | grep -v grep", (False, False, False)),
        ("grep -rn 'adb install' docs/ ; ls android/gradle", (False, False, False)),
        ("echo \"use gradle; adb install x\" > note.txt", (False, False, False)),
        ("git commit -m 'no raw adb install (gradle too)'", (False, False, False)),
        ("adb devices && adb shell dumpsys package x", (False, False, False)),
    ]
    bad = 0
    for line, want in cases:
        got = raw(line)
        bad += got != want
        print("%s %s%s" % ("ok  " if got == want else "FAIL", line, "" if got == want else ": got %s, wanted %s" % (got, want)))
    home = "/home/x/projects/"
    typed = [
        (home + "snes-ds", "adb install -r x.apk", "install"),   # (the workspace's own folder: it wasn't blocked, #211)
        (home + "snes-ds/", "/mnt/c/x/adb.exe -s 1 install -r gba-ds/dist/x.apk", "install"),
        (home + "snes-ds", "adb devices", ""),
        (home + "snes-ds", "cd archive/tww-spike && ./gradlew build", ""),
        (home + "snes-ds", "cd gba-ds/android && ./gradlew build", "build"),
        (home + "snes-ds/retrods-x", "adb install x.apk", "install"),
        (home + "snes-ds/retrods-x/android", "gradle build", "build"),
        (home + "retrods-site", "adb install x.apk", ""),
        (home + "retrodx", "adb install x.apk", ""),
    ]
    for cwd, line, want in typed:
        got = judge(cwd, line)
        bad += got != want
        print("%s in %s: %s%s" % ("ok  " if got == want else "FAIL", cwd, line, "" if got == want else ": got %r, wanted %r" % (got, want)))
    print("self-test: %s" % ("all passed" if not bad else "%d failed" % bad))
    return 1 if bad else 0


def main():
    if sys.argv[1:2] == ["--self-test"]:
        return self_test()
    try:
        data = json.load(sys.stdin)
    except Exception:
        return 0
    if data.get("tool_name") != "Bash":
        return 0
    cmd = (data.get("tool_input") or {}).get("command", "")
    # (what the scripts themselves run doesn't come through here: only what's typed)
    what = judge(data.get("cwd") or "", cmd)
    if what == "install":
        print("Blocked: a raw adb install. Use scripts/install-duo.sh: it backs the owner's states up first and won't install "
              "while RetroDS is in front. It asks only for a clean tree.", file=sys.stderr)
        return 2
    if what == "build":
        print("Blocked: an Android build outside scripts/build-local.sh. Use that: it builds as CI does, signed to install over "
              "the Duo's build. It asks only for a clean tree.", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
