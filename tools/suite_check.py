#!/usr/bin/env python3
"""Every game, file and page in the suite (#99): fails, naming what's
missing, when something new would fall outside the suite's patterns (#94,
#96) without anyone noticing. No app, no ROM, a second or two;
scripts/pr-check.sh runs it on every pull request.

    tools/suite_check.py        the check (exit 1 on a failure)
    tools/suite_check.py test   its self-test: each failure made on purpose

Fails when:
  games    a game in tools/games.py's GAMES has no rules page, a rules page
           in docs/games/ has no game, a game isn't on Help's Supported Games
           list (a row's helpTitle in the table of game modules, src/modules.h:
           the rows are in src/game_<x>.c and src/modules.c) or that list names one the
           table hasn't (but those another app plays: PLAYED_ELSEWHERE), a game's system isn't one of src/system.c's, a
           game's second screen (src/game_<x>.c) isn't its game's own
  cases    a game has no tests/regress/<tag>.json, a rule of its (not
           retired) is named by no case and isn't on the file's by_hand
           list, a case names a rule no page has, or a fresh boot is
           marked "heavy" (every check runs the fresh boots, #147)
  soaks    a game has no soak, or its soak is no longer than a short one
           (the app's soaks: "ticks" over "short_ticks", regress.py's
           SHORT_SOAK_TICKS by default; a check's: on regress.py's
           SOAK_CHECKS and reading RETRODS_SOAKS for its two lengths)
  shaders  a game has no case that shows its second screen's page under a
           CRT shader and reads in the log how many lines the page says it
           has, or it doesn't fail where the log says the page is plain
           (#238: a page that forgets ui_shader_over looks right until a
           player turns a shader on). A game left out: NO_PAGE_SHADER, with why
  parts    a check split into cases side by side ("part": [k, n], #106)
           isn't parts 1 to n each once, or its function doesn't take its
           share (check_part())
  files    a file on MENU isn't on UI too (a change to the pause menu runs
           the theme check, #103); a test tool's pattern
           (tools/regress_changed.py's TOOLS) matches no case
  pages    a page RetroDS draws isn't in the theme check (tools/theme_check.py's
           RUNS, each page with its MARKS): every Settings page, pause menu
           page, Help tab, integration, Look and Feel group and pause menu
           layout the source lists, found by the page's description in RUNS
           ("Settings > NAME", "the NAME page", "Help...: NAME", "Settings >
           Integrations, NAME chosen", "Settings > Look and Feel, NAME
           chosen", "NAME:" for a layout)

Warns (doesn't fail) when:
  - a file under src/ or tools/ is on none of tools/regress_changed.py's
    lists (a game's OWN, GROUPS, SHARED, EVERY, NO_EFFECT, MENU, TOOLS):
    until it's placed, a change to one under src/ runs the short set and to
    a new tool nothing (#147: it failed the check, on a branch that had only added a
    file);
  - a case has no recorded time in any worktree (build/regress-times.json:
    the suite runs the longest first; until its first run it is guessed);
  - a script under scripts/ or tools/ runs make without -j, or a tool
    under tools/ runs the app, the harness or a build with nothing side by
    side (no --jobs, no pool) and no "serial:" comment saying why;
  - a game has no fresh-boot case (a case with "fresh_boot");
  - a pattern on one of regress_changed.py's lists matches no file.
"""
import copy
import glob
import json
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import games            # noqa: E402
import regress_changed  # noqa: E402

ROOT = games.REPO
RULE = re.compile(r"^\*\*([A-Z0-9]+-\d+)\.(.*)$", re.M)


# Games on Help's Supported Games list that another app plays, not RetroDS:
# no rules page, cases or soak here (the owner, Dec 14, 2026). Its title, and why.
PLAYED_ELSEWHERE = {
    "NFL 2K5 (Beta)": "played in RetroDX, from the Xbox games folder RetroDS hands it (#128)",
}


# Games whose second screen no shader goes over: no case for it (check_shaders). Its tag, and why.
NO_PAGE_SHADER = {
    "ccr": "a Dreamcast game: no CRT shader runs over that system's second screen (src/game.c's draw_game)",
    "dc": "its second screen is the VMU, an LCD of its own (docs/MENUS.md, Shader)",
    "drill": "a Dreamcast game: no CRT shader runs over that system's second screen (src/game.c's draw_game)",
    "cv": "a Dreamcast game: no CRT shader runs over that system's second screen (src/game.c's draw_game)",
}
# What the app says of a page under a CRT shader (src/ui.c's crt_page_draw): its lines, or that it gave none
PAGE_LINES = "shader: the second screen's page: "
PAGE_PLAIN = "shader: the second screen's page is plain: it doesn't say how many lines it has"


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8") as f:
        return f.read()


def git_files(*paths, untracked=True):
    out = subprocess.run(["git", "-C", ROOT, "ls-files", "--"] + list(paths), capture_output=True, text=True).stdout.split()
    if untracked:
        out += subprocess.run(["git", "-C", ROOT, "ls-files", "--others", "--exclude-standard", "--"] + list(paths),
                              capture_output=True, text=True).stdout.split()
    return sorted(set(f for f in out if os.path.exists(os.path.join(ROOT, f))))


def block(text, start):
    """the source from the line naming start to the closing '};'"""
    i = text.find(start)
    if i < 0:
        return ""
    j = text.find("};", i)
    return text[i:j if j > 0 else len(text)]


def collect():
    """what the checks look at, read once: a dict the self-test changes"""
    import regress       # (Pillow)
    import theme_check   # (numpy)
    lib, menu_c, config_c, system_c = read("src/library.c"), read("src/pause_menu.c"), read("src/config.c"), read("src/system.c")
    scripts = {}
    for f in git_files("scripts", "tools"):
        if f.endswith(".sh") or f.endswith(".py"):
            scripts[f] = read(f)
    return {
        "games": {tag: {"name": g[0], "page": g[3], "prefix": g[4], "system": g[5]} for tag, g in games.GAMES.items()},
        "docs": {os.path.basename(p): read(os.path.relpath(p, ROOT)) for p in glob.glob(os.path.join(ROOT, "docs", "games", "*.md"))},
        "cases": {os.path.basename(p): json.load(open(p)) for p in glob.glob(os.path.join(ROOT, "tests", "regress", "*.json"))},
        "own": copy.deepcopy(regress_changed.OWN), "shared": list(regress_changed.SHARED), "every": list(regress_changed.EVERY),
        "groups": copy.deepcopy(regress_changed.GROUPS), "no_effect": list(regress_changed.NO_EFFECT),
        "menu": list(regress_changed.MENU), "tools": copy.deepcopy(regress_changed.TOOLS),
        "ui": list(regress_changed.UI), "android": list(regress_changed.ANDROID), "checked": regress_changed.CHECKED,
        "changed_unlisted": regress_changed.on_no_list(regress_changed.changed_files(regress_changed.default_base())),
        "files": git_files(*regress_changed.CHECKED), "all_files": git_files(),
        "systems": re.findall(r'\.key\s*=\s*"(\w+)"', system_c),
        # (Help's Supported Games: the game modules' lines, each row's helpTitle,
        # and the game another app plays, src/library.c's playedElsewhere)
        "supported": [t for f in git_files("src") if f.endswith(".c") for t in re.findall(r'\.helpTitle\s*=\s*"([^"]+)"', read(f))] +
                     re.findall(r'\{\s*"([^"]+)",', block(lib, "playedElsewhere[] =")),
        # (Settings' tiles: setPages, then System, the older panel)
        "settings_pages": re.findall(r'\{\s*N_\("([^"]+)"\)', block(lib, "setPages[SP_SYSTEM] =")) +
                          re.findall(r'i == SP_SYSTEM \? "([^"]+)"', lib)[:1],
        "help_tabs": re.findall(r'"([^"]+)"', block(lib, "tabName[2] =").split("\n")[0]),
        "integrations": re.findall(r'^\s*\{\s*"([^"]+)",', block(lib, "integrations[] ="), re.M),  # (a group's name, not its rows: { "SteamGridDB", { "steamgriddb", ...)
        "appearance_groups": re.findall(r'\{\s*N_\("([^"]+)"\),', block(lib, "appearanceGroups[] =")),
        "pause_pages": re.findall(r'"([^"]+)"', block(menu_c, "pageNames[N_PAGES] =").split("\n")[0]),
        "pause_layouts": re.findall(r'\{\s*"\w+",\s*"([^"]+)"', block(config_c, "chPauseMenu[] =").split("\n")[0]),
        "theme_pages": [(p[0], p[1]) for r in theme_check.RUNS for p in r["pages"]],
        "marks": dict(theme_check.MARKS),
        "check_games": "\n".join(read(f) for f in git_files("tools") if re.match(r"tools/check(_\w+|s_\w+)\.py$", f)),   # (check_games.py, check_lib.py, each game's checks_<game>.py)
        "crt_shaders": re.findall(r'\{\s*"([^"]+)",\s*"[^"]+",\s*SH_CRT_', config_c), "ui_c": read("src/ui.c"), "no_page_shader": dict(NO_PAGE_SHADER),
        "soak_checks": list(regress.SOAK_CHECKS), "short_ticks": regress.SHORT_SOAK_TICKS,
        "scripts": scripts,
        "times": regress.recorded_times(),
        "roms": {tag: games.rom(tag) is not None for tag in games.GAMES},
    }


def match(path, pats):
    return regress_changed.match(path, pats)


def words(s):
    return set(re.findall(r"[a-z0-9]+", s.lower().replace("'", "")))


def rules(text):
    """[(id, retired)] of a rules page"""
    out = []
    for m in RULE.finditer(text):
        rest = m.group(2)
        t = re.match(r"\s*([^*]*)\*\*(.*)", rest)
        after = t.group(2) if t else rest
        out.append((m.group(1), "retired" in after[:60].lower()))
    return out


def all_cases(d):
    out = []
    for spec in d["cases"].values():
        for c in spec.get("cases", []):
            c = dict(c)
            c["game"] = spec.get("game")
            out.append(c)
    return out


def is_soak(c, d):
    return "soak" in c or c.get("check") in d["soak_checks"]


# ------------------------------------------------------------------ checks

def check_games(d, fail, warn):
    G = d["games"]
    for tag, g in G.items():
        if g["page"] not in d["docs"]:
            fail("games: %s's rules page docs/games/%s isn't there (tools/games.py's GAMES)" % (tag, g["page"]))
        else:
            bad = [r for r, _ in rules(d["docs"][g["page"]]) if not r.startswith(g["prefix"] + "-")]
            if bad:
                fail("games: docs/games/%s has rules without %s's prefix %s-: %s" % (g["page"], tag, g["prefix"], " ".join(bad)))
        if g["system"] not in d["systems"]:
            fail("games: %s's system %r isn't one of src/system.c's (%s)" % (tag, g["system"], ", ".join(d["systems"])))
        if tag not in d["own"]:
            fail("games: %s has no file list in tools/regress_changed.py's OWN (its sources, rules page, cases and tools: --changed runs it from them)" % tag)
    for page, text in sorted(d["docs"].items()):
        ids = [r for r, _ in rules(text)]
        if ids and page not in [g["page"] for g in G.values()]:
            fail("games: docs/games/%s has rules (%s...) but no game in tools/games.py's GAMES names it" % (page, ids[0]))
    for tag in d["own"]:
        if tag not in G:
            fail("games: tools/regress_changed.py's OWN has %r, which isn't a game in tools/games.py's GAMES" % tag)
    # Help's Supported Games list (the game modules' helpTitle) and the table: each title has
    # a game whose name's words are all in it, and each game a title; a game
    # another app plays (PLAYED_ELSEWHERE) has nothing of RetroDS's to test
    for title in d["supported"]:
        if title in PLAYED_ELSEWHERE:
            continue
        if not any(words(g["name"]) <= words(title) for g in G.values()):
            fail("games: Help's Supported Games lists %r (a game module's helpTitle, src/modules.h), which no game in tools/games.py's GAMES is" % title)
    for tag, g in G.items():
        if not any(words(g["name"]) <= words(t) for t in d["supported"]):
            fail("games: %s (%s) isn't on Help's Supported Games list (no game module's helpTitle names it: src/modules.h)" % (tag, g["name"]))
    # a game's second screen in a play session is its own file
    for f in d["files"]:
        if re.match(r"src/game_\w+\.c$", f) and not any(match(f, pats) for pats in d["own"].values()):
            fail("games: %s (a game's second screen) is no game's own (tools/regress_changed.py's OWN)" % f)


def check_cases(d, fail, warn):
    cases = all_cases(d)
    known = set()
    for tag, g in d["games"].items():
        name = tag + ".json"
        if name not in d["cases"] or d["cases"][name].get("game") != tag:
            fail("cases: %s has no tests/regress/%s (its cases, with \"game\": \"%s\"; docs/TESTING.md, Adding a game to the suite)" % (tag, name, tag))
            continue
        if not d["cases"][name].get("cases"):
            fail("cases: tests/regress/%s has no cases" % name)
        if g["page"] not in d["docs"]:
            continue
        hand = d["cases"][name].get("by_hand", {})
        covered = set()
        for c in cases:
            covered |= set(c.get("rules", []))
        page_rules = rules(d["docs"][g["page"]])
        known |= {r for r, _ in page_rules}
        missing = [r for r, retired in page_rules if not retired and r not in covered and r not in hand]
        if missing:
            fail("cases: %s's rules no case names (and not on tests/regress/%s's by_hand list): %s" % (tag, name, " ".join(missing)))
        if not any(c.get("fresh_boot") for c in cases if c["game"] == tag):
            warn("cases: %s has no fresh-boot case (\"fresh_boot\": a start from the title, not a state)" % tag)
    for c in cases:
        if c.get("fresh_boot") and c.get("heavy"):
            fail("cases: %s is a fresh boot marked \"heavy\": every check runs the fresh boots (a crash on every fresh start once "
                 "shipped, #29); mark another slow case instead" % c.get("id"))
        bad = [r for r in c.get("rules", []) if r not in known and re.match(r"[A-Z0-9]+-\d+$", r)]
        if bad:
            fail("cases: %s names rules no game's page has: %s" % (c.get("id"), " ".join(bad)))


def check_function_reads(text, check, var):
    """True when a check's function (tools/checks_<game>.py) reads var"""
    m = re.search(r'"%s":\s*\("\w+",\s*(\w+)\)' % re.escape(check), text)
    if not m:
        return None
    body = re.search(r"^def %s\(.*?(?=^def |\Z)" % m.group(1), text, re.M | re.S)
    return bool(body and var in body.group(0))


def check_soaks(d, fail, warn):
    cases = all_cases(d)
    for tag in d["games"]:
        mine = [c for c in cases if c["game"] == tag and is_soak(c, d)]
        if not mine:
            fail("soaks: %s has no soak (a case with \"soak\": the app's random taps and presses, short in a branch's check, whole in the heavy run)" % tag)
        for c in mine:
            if "soak" in c:
                full, short = c["soak"].get("ticks", 3000), c["soak"].get("short_ticks", d["short_ticks"])
                if full <= short:
                    fail("soaks: %s's soak has no short length apart from its whole one (ticks %d, short_ticks %d)" % (c["id"], full, short))
            else:
                reads = check_function_reads(d["check_games"], c["check"], "RETRODS_SOAKS")
                if reads is None:
                    fail("soaks: %s's check %s isn't in a CHECKS table of tools/checks_<game>.py" % (c["id"], c["check"]))
                elif not reads:
                    fail("soaks: %s's check %s doesn't read RETRODS_SOAKS: no short length for a pull request's run" % (c["id"], c["check"]))
    for c in cases:
        if "soak" in c.get("check", "") and c["check"] not in d["soak_checks"]:
            fail("soaks: %s's check %s is a soak not on tools/regress.py's SOAK_CHECKS (its short run's time is kept apart there)" % (c["id"], c["check"]))


def check_shaders(d, fail, warn):
    """each game's page under a CRT shader (#238): a case with one on, drawn
    by OpenGL ES 2 (no other renderer runs them), whose log checks want the
    page's lines and refuse a plain page; not a heavy one alone, which no
    pull request would run"""
    if not d["crt_shaders"] or PAGE_LINES not in d["ui_c"] or PAGE_PLAIN not in d["ui_c"]:
        fail("shaders: src/config.c's CRT shaders, or what src/ui.c logs of a page's lines (%r, %r), aren't found: "
             "change tools/suite_check.py with them" % (PAGE_LINES, PAGE_PLAIN))
        return
    for tag in d["no_page_shader"]:
        if tag not in d["games"]:
            fail("shaders: NO_PAGE_SHADER has %r, which isn't a game in tools/games.py's GAMES" % tag)
    cases = all_cases(d)
    for tag in d["games"]:
        if tag in d["no_page_shader"]:
            continue
        on = [c for c in cases if c["game"] == tag and c.get("settings", {}).get("shader") in d["crt_shaders"] and
              c.get("env", {}).get("SDL_RENDER_DRIVER") == "opengles2" and not c.get("heavy")]

        def says(c):
            logs = [k for k in c.get("checks", []) if k.get("type") in ("log", "no_log")]
            return (any(k["type"] == "log" and PAGE_LINES in k["match"] for k in logs) and
                    any(k["type"] == "no_log" and re.search(k["match"], PAGE_PLAIN, re.M) for k in logs))
        if not any(says(c) for c in on):
            fail("shaders: %s has no case for its page under a CRT shader (\"settings\": {\"shader\": \"crt-gdv-mini\"}, \"env\": {\"SDL_RENDER_DRIVER\": \"opengles2\"}, "
                 "a \"log\" check for \"^%sN lines in \", a \"no_log\" check that finds \"is plain\"; not \"heavy\")%s: its page has to say how many "
                 "lines it has (ui_shader_over; docs/ARCHITECTURE.md, Adding a game; docs/TESTING.md, Adding a game to the suite)"
                 % (tag, PAGE_LINES, ": %s don't check it" % " ".join(c["id"] for c in on) if on else ""))


def check_parts(d, fail, warn):
    """a check split into cases run side by side (#106: "part": [k, n]):
    its parts are 1 to n, each once, and its function takes its share"""
    split = {}
    for c in all_cases(d):
        if "part" in c:
            split.setdefault(c["check"], []).append(c)
    for check, cs in sorted(split.items()):
        ns = {c["part"][1] for c in cs}
        ks = sorted(c["part"][0] for c in cs)
        if len(ns) != 1 or ks != list(range(1, max(ns) + 1)):
            fail("parts: %s's cases (%s) aren't parts 1 to n of one n, each once (got %s): a share of its rows would go unchecked"
                 % (check, " ".join(c["id"] for c in cs), " ".join("%d/%d" % tuple(c["part"]) for c in cs)))
        reads = check_function_reads(d["check_games"], check, "check_part()")
        if not reads:
            fail("parts: %s is split into parts but its function (tools/checks_<game>.py) doesn't take its share (check_part()): each part would run every row" % check)


def check_files(d, fail, warn):
    lists = list(d["own"].values()) + [pats for _, pats in d["groups"].values()] + [d["shared"], d["every"], d["no_effect"], d["menu"], list(d["tools"])]
    for f in d["files"]:
        if not any(match(f, pats) for pats in lists):
            warn("files: %s is on none of tools/regress_changed.py's lists: a game's OWN (its own file), SHARED (the app's own code: the short set), "
                 "EVERY (every game's cases stand on it), GROUPS (the app's cases' and the like), NO_EFFECT (nothing the suite runs), MENU (the pause menu) or TOOLS (a test tool: the cases that use it). Until then a "
                 "change to it runs %s" % (f, "the short set" if f.startswith("src/") else "nothing"))
    for f in d["changed_unlisted"]:
        if not f.startswith(tuple(d["checked"])):   # (those are said above)
            warn("files: this branch changes %s, on none of tools/regress_changed.py's lists: the check will run every game for it. Put it on TOOLS (the cases that use it), "
                 "NO_EFFECT (nothing the suite runs) or a game's OWN first, unless every game is meant" % f)
    for f in d["files"]:
        if match(f, d["menu"]) and not match(f, d["ui"]):
            fail("files: %s is on MENU but not on UI: a change to the pause menu has to run the theme check" % f)
    ids = [c.get("id", "") for c in all_cases(d)]
    for tool, pats in sorted(d["tools"].items()):
        for p in pats:
            if not any(match(i, [p]) for i in ids):
                fail("files: tools/regress_changed.py's TOOLS has %s for %s, which matches no case: a change to the tool would run nothing" % (p, tool))
    named = [("TOOLS", t) for t in d["tools"]] + [("OWN[%s]" % t, p) for t, pats in d["own"].items() for p in pats] + [("SHARED", p) for p in d["shared"]] + \
            [("EVERY", p) for p in d["every"]] + [("GROUPS[%s]" % g, p) for g, (_, pats) in d["groups"].items() for p in pats] + \
            [("NO_EFFECT", p) for p in d["no_effect"]] + [("MENU", p) for p in d["menu"]] + [("UI", p) for p in d["ui"]] + [("ANDROID", p) for p in d["android"]]
    for where, p in named:
        if not any(match(f, [p]) for f in d["all_files"]):
            warn("files: tools/regress_changed.py's %s has %s, which matches no file" % (where, p))


def check_pages(d, fail, warn):
    pages, marks = d["theme_pages"], d["marks"]
    descs = [desc for _, desc in pages]
    for name, _ in pages:
        if name not in marks:
            fail("pages: the theme check's page %s has no MARKS entry (what it must have drawn: a page that didn't open fails)" % name)
    for name in marks:
        if name not in [n for n, _ in pages]:
            fail("pages: the theme check's MARKS has %s, which no run takes a picture of" % name)

    def need(what, items, pattern, shown, where):
        for it in items:
            rx = re.compile(pattern % re.escape(it))
            if not any(rx.search(x) for x in descs):
                fail("pages: %s %r (%s) isn't in the theme check: no page in tools/theme_check.py's RUNS described as \"%s\"" % (
                    what, it, where, shown % it))
    need("the Settings page", d["settings_pages"], r"Settings > %s\b", "Settings > %s", "src/library.c's Settings tiles: setPages and System")
    need("the pause menu page", d["pause_pages"], r"\bthe %s page\b", "the %s page", "src/pause_menu.c's pageNames")
    need("the Help tab", d["help_tabs"], r"Help[^:]*: %s\b", "Help: %s", "src/library.c's tabName")
    need("the integration", d["integrations"], r"Settings > Integrations, %s chosen", "Settings > Integrations, %s chosen", "src/library.c's integrations")
    need("the Look and Feel group", d["appearance_groups"], r"Settings > Look and Feel, %s chosen", "Settings > Look and Feel, %s chosen", "src/library.c's appearanceGroups")
    need("the pause menu layout", d["pause_layouts"], r"\b%s:", "%s: ...", "src/config.c's chPauseMenu")


def check_times(d, fail, warn):
    if not d["times"]:
        warn("times: no case has a recorded time in any worktree yet (build/regress-times.json): the first run orders them by kind")
        return
    for c in all_cases(d):
        need = c.get("needs", [c["game"]])
        if not all(d["roms"].get(t) for t in need):
            continue   # (skipped here: never timed)
        if c["id"] not in d["times"] and c["id"] + ":short" not in d["times"]:
            warn("times: %s has no recorded time (build/regress-times.json in any worktree): ordered by a guess until it has run" % c["id"])


MAKE = re.compile(r"(?:^|[;&|(!]|\b(?:then|do|else|if|while|until)\b)\s*make\b([^;&|>]*)")
RUNNER = re.compile(r"look\.run\(|\bHARNESS\b|retrods-harness(?!\.c)|\[\s*[\"']make[\"']")
PARALLEL = re.compile(r"ThreadPoolExecutor|ProcessPoolExecutor|multiprocessing|--jobs")


def check_serial(d, fail, warn):
    for f, text in sorted(d["scripts"].items()):
        if f.endswith(".sh"):
            for n, line in enumerate(text.split("\n"), 1):
                code = re.sub(r'"[^"]*"|\'[^\']*\'', '""', line.split("#", 1)[0] if not line.lstrip().startswith("#") else "")
                for m in MAKE.finditer(code):
                    if not re.search(r"-j|-n\b|\$\{?(j|jobs|JOBS)\b", m.group(1)):   # (-n: a dry run)
                        warn("serial: %s:%d runs make without -j (-j\"$(nproc)\": the whole PC)" % (f, n))
        elif f.endswith(".py") and f.startswith("tools/") and f != "tools/suite_check.py":
            if RUNNER.search(text) and not PARALLEL.search(text) and not re.search(r"#.*\bserial:", text):
                warn("serial: %s runs the app, the harness or a build with nothing side by side (no --jobs, no pool) "
                     "and no \"serial:\" comment saying why" % f)


CHECKS = [check_games, check_cases, check_soaks, check_shaders, check_parts, check_files, check_pages, check_times, check_serial]


def run_checks(d):
    fails, warns = [], []
    for c in CHECKS:
        c(d, fails.append, warns.append)
    return fails, warns


# ------------------------------------------------------------------ self-test

def self_test():
    """each failure made on purpose on a copy of what was read: the check
    must find it, and name it"""
    base = collect()
    f0, w0 = run_checks(base)
    bad = 0

    def expect(what, change, needle, kind="fail"):
        nonlocal bad
        d = copy.deepcopy(base)
        change(d)
        f, w = run_checks(d)
        new = [x for x in (f if kind == "fail" else w) if x not in (f0 if kind == "fail" else w0)]
        hit = [x for x in new if needle in x]
        bad += not hit
        print("%s %s%s" % ("ok  " if hit else "FAIL", what, ": %s" % hit[0] if hit else ": nothing found with %r (found: %s)" % (needle, new)))

    def add_game(d):
        d["games"]["ct"] = {"name": "Chrono Trigger", "page": "chrono-trigger.md", "prefix": "CT", "system": "snes"}
        d["docs"]["chrono-trigger.md"] = "**CT-1. The map.** Something.\n"

    expect("a cases file removed", lambda d: d["cases"].pop("sm.json"), "sm has no tests/regress/sm.json")
    expect("a new game with no file list, no cases, no soak", add_game, "ct has no file list")
    expect("... and no cases", add_game, "ct has no tests/regress/ct.json")
    expect("... and not on Help's list", add_game, "ct (Chrono Trigger) isn't on Help")
    expect("a rules page with no game", lambda d: d["docs"].__setitem__("new-game.md", "**NG-1. A rule.** x\n"), "new-game.md has rules")
    expect("a rule no case names", lambda d: d["docs"].__setitem__("super-metroid.md", d["docs"]["super-metroid.md"] + "\n**SM-99. A new rule.** x\n"), "SM-99")
    expect("a case naming a rule no page has", lambda d: d["cases"]["sm.json"]["cases"][0].setdefault("rules", []).append("SM-98"), "SM-98")
    expect("a game on Help's list the table hasn't", lambda d: d["supported"].append("Not A Game Of Ours"), "Not A Game Of Ours")
    expect("... one another app plays is let through, any other isn't", lambda d: d["supported"].extend(["NFL 2K5 (Beta)", "Not A Game Of Ours"]), "Not A Game Of Ours")

    def heavy_boot(d):
        for c in d["cases"]["sm.json"]["cases"]:
            if c.get("fresh_boot"):
                c["heavy"] = True
    expect("a fresh boot marked heavy", heavy_boot, "is a fresh boot marked")

    def no_soak(d):
        d["cases"]["yi.json"]["cases"] = [c for c in d["cases"]["yi.json"]["cases"] if "soak" not in c]
    expect("a game's soak removed", no_soak, "yi has no soak")

    def short_soak(d):
        for c in d["cases"]["sm.json"]["cases"]:
            if "soak" in c:
                c["soak"]["ticks"] = 200
    expect("a soak no longer than a short one", short_soak, "no short length")
    expect("a soak check not reading RETRODS_SOAKS", lambda d: d.__setitem__("check_games", d["check_games"].replace("RETRODS_SOAKS", "X")), "doesn't read RETRODS_SOAKS")
    expect("a soak check off SOAK_CHECKS", lambda d: d["soak_checks"].clear(), "ff6soak is a soak not on tools/regress.py's SOAK_CHECKS")

    def no_shader(d):
        d["cases"]["yi.json"]["cases"] = [c for c in d["cases"]["yi.json"]["cases"] if c.get("settings", {}).get("shader") not in d["crt_shaders"]]
    expect("a game with no case for its page under a CRT shader", no_shader, "yi has no case for its page under a CRT shader")

    def unread(kind):
        def change(d):
            for c in d["cases"]["dkc.json"]["cases"]:
                if c.get("settings", {}).get("shader") in d["crt_shaders"]:
                    c["checks"] = [k for k in c["checks"] if k["type"] != kind]
        return change
    expect("... one that doesn't read the page's lines", unread("log"), "dkc has no case for its page under a CRT shader")
    expect("... one that lets a plain page through", unread("no_log"), "dkc has no case for its page under a CRT shader")

    def heavy_shader(d):
        for c in d["cases"]["yi.json"]["cases"]:
            if c.get("settings", {}).get("shader") in d["crt_shaders"]:
                c["heavy"] = True
    expect("... only in the heavy run", heavy_shader, "yi has no case for its page under a CRT shader")
    expect("... a new game", add_game, "ct has no case for its page under a CRT shader")
    expect("a game left out of it that isn't one", lambda d: d["no_page_shader"].__setitem__("ct", "x"), "NO_PAGE_SHADER has 'ct'")
    expect("the log's line changed", lambda d: d.__setitem__("ui_c", d["ui_c"].replace("second screen's page", "page")), "aren't found")

    def drop_part(d):
        d["cases"]["ff6.json"]["cases"] = [c for c in d["cases"]["ff6.json"]["cases"] if c.get("part", [0])[0] != 3]
    expect("a part of a split check removed", drop_part, "aren't parts 1 to n")
    expect("a split check not taking its share", lambda d: d.__setitem__("check_games", d["check_games"].replace("check_part()", "x()")), "doesn't take its share")
    expect("a new src/ file on no list", lambda d: d["files"].append("src/newgame.c"), "src/newgame.c is on none", "warn")
    expect("a new game screen shared", lambda d: (d["files"].append("src/game_ct.c"), d["shared"].append("src/game_ct.c")), "src/game_ct.c (a game's second screen)")
    expect("the pause menu off UI", lambda d: d.__setitem__("ui", [p for p in d["ui"] if p != "src/pause_menu.[ch]"]), "src/pause_menu.c is on MENU but not on UI")
    expect("a changed file outside src/ and tools/ on no list", lambda d: d["changed_unlisted"].append("assets/consoles/new.con"), "this branch changes assets/consoles/new.con", "warn")
    expect("a new tool on no list", lambda d: d["files"].append("tools/ct_map.py"), "tools/ct_map.py is on none", "warn")
    expect("a test tool whose cases are gone", lambda d: d["tools"].__setitem__("tools/update_mock.py", ["app-nothing-*"]), "app-nothing-* for tools/update_mock.py")
    expect("a theme page left out (Settings > System)", lambda d: d.__setitem__("theme_pages", [p for p in d["theme_pages"] if p[0] != "settings-system"]), "page 'System'")
    expect("a new Settings page", lambda d: d["settings_pages"].append("Cloud"), "'Cloud'")
    expect("a new pause menu page", lambda d: d["pause_pages"].append("Map"), "'Map'")
    expect("a new integration", lambda d: d["integrations"].append("Daijisho"), "'Daijisho'")
    expect("a new Look and Feel group", lambda d: d["appearance_groups"].append("Sounds"), "'Sounds'")
    expect("a new pause menu layout", lambda d: d["pause_layouts"].append("Carousel"), "'Carousel'")
    expect("a theme page without MARKS", lambda d: d["marks"].pop("help"), "help has no MARKS")
    expect("make without -j", lambda d: d["scripts"].__setitem__("scripts/new.sh", "#!/bin/sh\ncd x && make tools >/dev/null\n"), "scripts/new.sh:2", "warn")
    expect("a runner one at a time", lambda d: d["scripts"].__setitem__("tools/ct_cases.py", "for c in CASES:\n    look.run(c)\n"), "tools/ct_cases.py runs", "warn")

    def no_time(d):
        # (a made-up case: a real one may have no time yet on a branch that
        # adds cases, or in a new worktree, and then its warning isn't new:
        # this failed 4 checks for no fault, #147)
        d["times"] = {"sm-soak": 100.0}
        d["roms"] = {t: True for t in d["roms"]}
        d["cases"]["sm.json"]["cases"].append({"id": "sm-made-up", "rules": []})
    expect("a case with no recorded time", no_time, "sm-made-up has no recorded time", "warn")
    # make in a string, or with -j: nothing new at all
    d = copy.deepcopy(base)
    d["scripts"]["scripts/new.sh"] = "echo \"(make tools)\"\nmake -j8 tools\n"
    f, w = run_checks(d)
    if (f, w) != (f0, w0):
        bad += 1
        print("FAIL make in a string or with -j: found %s" % [x for x in f + w if x not in f0 + w0])
    else:
        print("ok   make in a string or with -j isn't one")
    print("self-test: %s" % ("all passed" if not bad else "%d failed" % bad))
    return 1 if bad else 0


def main(argv):
    if argv[1:2] == ["test"]:
        return self_test()
    fails, warns = run_checks(collect())
    for x in fails:
        print("FAIL " + x)
    for x in warns:
        print("warn " + x)
    print("suite check: %s, %d warning%s" % ("%d failed" % len(fails) if fails else "every game, file and page in the suite",
                                              len(warns), "" if len(warns) == 1 else "s"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
