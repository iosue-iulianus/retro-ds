#!/usr/bin/env python3
"""The theme check (issue #86): every UI page RetroDS draws, in every colour
the player can set: Light/dark mode (theme: dark, light) times Color (accent:
red, purple, blue, teal, green, orange, pink), 14 combinations.

    tools/theme_check.py                 every page in all 14 (about 2 minutes, host)
    tools/theme_check.py --pages 'pause-*' --combos dark-red,light-teal
    tools/theme_check.py --list          the pages and what opens each
    tools/theme_check.py test            its self-test (no app, no ROM)

Each page is one start of the real app without a screen (tools/look.py) with
RETRODS_THEME_AUDIT set: it opens the page once, then takes its picture in
each combination in turn, switched live (the script's THEME: line, as
Settings puts them to use; #87). Beside each picture the app writes what that
frame drew that the theme decides (text, icons, keys, panels, fills: ui.c's
audit_add), with its rect and colour. Per page and combination:

  contrast   every piece of text against what is behind it, measured on the
             picture: the text's colour as drawn (its alpha over the
             background) against the middle colour of a ring round it.
             The floors are what's hard to read (the owner, Dec 10, 2026, #87;
             not WCAG's 4.5:1): 3:1 for text, 2:1 for icons and signs.
             Text that isn't in the picture (covered, scrolled away) is passed over.
  selected   on a screen with a selected key (or an amber one asking first)
             and plain keys: the selected one's face differs from every plain
             one's (3:1, or a colour difference of 25 in CIELAB).
  fixed      a surface (a fill, panel or key over 1 % of its screen) whose
             colour is the same in light and dark (it doesn't follow the
             theme), or a coloured one (text, icon, surface) the same in all
             seven colours where the accent should be (a fixed colour left
             in the code). Black dims and the amber of a button asking first
             (UI_WARN) are the theme's own.

Findings known and left for an issue to fix are in tests/theme-known.json
(--write-known #N records a run's): they are reported but don't fail the
run; any other finding fails it, and a known one no longer found is
reported, to take off the list. Pictures and contact sheets (the 14 side by side, a page
each: build/themes/sheets/<page>.png) and report.txt go to --out
(default build/themes). The ROMs: tools/games.py (Super Mario World for the
game's pages; the other games, where found, fill the game list).
"""
import argparse
import re
import colorsys
import fnmatch
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import zipfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import games  # noqa: E402
import look   # noqa: E402
import regress  # noqa: E402

REPO = games.REPO
THEMES = ("dark", "light")
ACCENTS = ("red", "purple", "blue", "teal", "green", "orange", "pink")   # config.c's chAccent
COMBOS = ["%s-%s" % (t, a) for t in THEMES for a in ACCENTS]

TEXT, ICON, SELECTED = 3.0, 2.0, 3.0
SELECTED_DE = 25.0
UI_WARN = (245, 166, 35)   # ui.h
# the theme's own fixed colours, which mean the same in every colour: the
# amber of a button asking first and its ink (ui.h's UI_WARN, UI_WARN_INK),
# and the red of Close game / Close RetroDS (pause_menu.c); the same amber
# as text on the light theme's pale panels (ui.c's, darker to be read)
OWN = {UI_WARN, (122, 82, 0), (150, 10, 10), (255, 112, 112), (200, 44, 44)}

# What each page must have drawn (its text, as the audit notes it): a page
# that didn't open, or a notice already gone, fails instead of passing empty
MARKS = {
    "list-grid": "Settings",
    "list-list": "Super Mario World",
    "list-grid-dock": "Test game 03",
    "list-list-dock": "Test game 05",
    "list-list-dock-mid": "Test game 05",
    "settings": "Look and Feel",
    "settings-in-game": "Save on quit",
    "settings-appearance": "Light/dark mode",
    "settings-appearance-menus": "Pause menu",
    "settings-appearance-art": "Top screen art",
    "settings-appearance-logos": "RetroDS logo size",
    "settings-appearance-achievements": "Banner position",
    "settings-screens": "Game screen",
    "settings-controls": "Left stick as D-pad",
    "settings-controls-cut": "Map buttons",
    "settings-speed": "Show FPS",
    "settings-integrations": "Sign in",
    "settings-integrations-sgdb": "SteamGridDB key",
    "settings-integrations-launchbox": "Disc and cartridge art",
    "settings-integrations-cocoon": "Export player files",
    "settings-integrations-esde": "RetroDS in ES-DE",
    "settings-system": "Updates",
    "settings-hotkeys": "Hotkey button",
    "game-page": "Continue",
    "game-page-state": "Quick save",
    "game-achievements": "Overwhelmed Ridley",
    "game-page-gallery": "Gallery",
    "game-settings": "Game screen",
    "game-settings-own": "Overlays",
    "setup-welcome": "Skip setup",
    "setup-files": "Allow",
    "setup-look": "Light/dark mode",
    "setup-games": "PlayStation BIOS",
    "setup-screen": "Second screen",
    "setup-screen-top": "The game",
    "setup-supported": "Games shown",
    "setup-pause": "Pause menu",
    "setup-art": "Open steamgriddb.com",
    "setup-achievements": "Sign in",
    "setup-updates": "Check now",
    "setup-done": "Done",
    "consoles": "PlayStation",
    "consoles-dock": "PlayStation",
    "retrodx-list": "Beta",
    "retrodx-install": "Install",
    "retrodx-driver": "The system driver",
    "retrodx-scale": "Recommended for this device",
    "retrodx-folder": "Your Xbox games",
    "retrodx-integrations": "RetroDX's settings",
    "vmupro-integrations": "VMU Pro address",
    "vmu-cards": "VMU cards",
    "vmu-cards-menu": "Move to the VMU Pro",
    "vmu-cards-delete": "It's kept in the backups.",
    "disc-cards": "Not now",
    "disc-pick": "CLAIRE",
    "disc-pick-second": "Not started yet",
    "disc-change": "Put in Disc 2?",
    "vmu-cards-two": "Use this card",
    "retrodx-style": "Controller style",
    "help": "Playing",
    "help-games": "Super Metroid",
    "update": "Update now",
    "update-downloading": "Cancel",
    "settings-updates": "Automatic checks",
    "settings-map-buttons": "Map all buttons",
    "map-buttons-one": "Press Up",
    "map-buttons-all": "Skip this button",
    "folder-picker": "Use this folder",
    "ra-loaded": "Final Fantasy VI",
    "ra-notice": "A notice for a test",
    "pause-game": "Resume",
    "pause-slot": "Slot 0",
    "pause-confirm": "Restart?",
    "pause-this-game": "Second screen backdrop",
    "pause-screens": "Game screen",
    "pause-bar": "All games",
    "pause-bar-keys": "All games",
    "pause-look": "Shader",
    "pause-controls": "Left stick as D-pad",
    "pause-fast-forward": "Rewind",
    "pause-system": "Show FPS",
    "cheats": "Infinite lives",
    "screenshot-card": "Save (A)",
    "notice": "Screenshot deleted",
    "gallery-game": "Save to Slot 0",
    "gallery-slot": "Save to Slot 0",
    "gallery-buttons": "Screenshot",
    "ra-list": "A real one",
    "ra-page-list": "Overwhelmed Ridley",
    "ra-page-subset": "Bonus 0 of 65",
    "ra-page-sorted": "Sort: Most points",
    "ra-page-grid": "Overwhelmed Ridley",
    "ra-page-grid-card": "17.5% of players have it",
    "ra-page-signed-out": "Not signed in",
    "ra-page-signed-out-ask": "Close game?",
    "ra-notice-card": "Achievement unlocked",
    "ra-notice-card-subset": "Set completed",
    "ra-notice-pill": "Bomb Torizo",
    "ra-notice-corner": "Achievement unlocked",
    "ra-notice-corner-note": "Sign-in failed",
}

# What the check found and is known: tests/theme-known.json, each finding (its
# combination, what and where, without the measured numbers) with the issue
# that fixes it. Known findings are reported and don't fail the run; any
# other does. A known one no longer found is reported, to take off the list.
KNOWN_FILE = os.path.join(REPO, "tests", "theme-known.json")


def signature(page, msg):
    """a finding without its measured numbers and colours: stable between runs"""
    m = re.sub(r"contrast [\d.]+:1 < [\d.]+: ", "contrast: ", msg)
    m = re.sub(r", #[0-9a-f]{6} on #[0-9a-f]{6}", "", m)
    m = re.sub(r" \(#[0-9a-f]{6}\)", "", m)
    m = re.sub(r": [\d.]+:1, difference [\d.]+$", "", m)
    m = re.sub(r", #[0-9a-f]{6}$", "", m)
    return "%s: %s" % (page, m)


def load_known():
    """{signature: issue}"""
    if not os.path.exists(KNOWN_FILE):
        return {}
    out = {}
    for issue, sigs in json.load(open(KNOWN_FILE)).get("known", {}).items():
        for sg in sigs:
            out[sg] = issue
    return out

# A test .cht for the cheats page (RetroArch's format)
CHEATS = """cheats = 3

cheat0_desc = "Infinite lives"
cheat0_code = "7E0DBE:63"
cheat0_enable = false

cheat1_desc = "Always big"
cheat1_code = "7E0019:01"
cheat1_enable = true

cheat2_desc = "Star power"
cheat2_code = "7E1490:FF"
cheat2_enable = false
"""


def press(b, gap=10):
    """a button pressed and let go, then a pause"""
    return ["+%d %s" % (gap, b), "+4 -"]


# the list as names or as a grid: a tap on the dock's list / grid button (by the D-pad the way there
# depends on the consoles there are games for, #269). X switched them until #170: it starts the game now
VIEW = ["+10 TAP:bottom:0.12,0.94", "+14 -"]
# a test's clock for a game's page (RETRODS_NOW): Dec 1, 2026, 4:00 PM where the tests run (TZ EST5)
GAME_PAGE_NOW = 1796158800


# The runs: each opens its pages in turn, a SHOT each (the page's name).
# Every page: (name, what it is). "mock": a stand-in server the run needs.
# tools/suite_check.py (#99) finds the source's pages here by what they are:
# "Settings > NAME" (each Settings tile), "the NAME page" (each pause menu
# page), "Help...: NAME" (each Help tab), "Settings > Integrations, NAME
# chosen" (each integration), "NAME:" (each pause menu layout). A page added
# to one of those lists in the source and not here fails it.
RUNS = [
    {
        "name": "list", "game": "smw", "state": "list", "more_games": True,
        "pages": [
            ("list-grid", "the game list as a grid of tiles, the first selected"),
            ("list-list", "the game list as names (X), the first selected"),
            ("settings", "Settings' first page: seven tiles and Back"),
            ("settings-in-game", "Settings > In-Game"),
            ("settings-appearance", "Settings > Look and Feel, Theme chosen (two panes, #93)"),
            ("settings-appearance-menus", "Settings > Look and Feel, Menus chosen, its rows selected"),
            ("settings-appearance-art", "Settings > Look and Feel, Library Art chosen (SteamGridDB off: every row greyed, and why)"),
            ("settings-appearance-logos", "Settings > Look and Feel, Library Logos chosen (every row greyed, and why)"),
            ("settings-appearance-achievements", "Settings > Look and Feel, Achievements chosen (Banner style, Banner position, Achievements page; #84)"),
            ("settings-screens", "Settings > Dual Screens"),
            ("settings-controls", "Settings > Controls"),
            ("settings-controls-cut", "Controls under a finger between two rows: the ones at its top and bottom cut off (#266)"),
            ("settings-speed", "Settings > Speed and Sound"),
            ("settings-integrations", "Settings > Integrations, RetroAchievements chosen (signed out: Sign in, #90)"),
            ("settings-integrations-sgdb", "Settings > Integrations, SteamGridDB chosen (its switch and key, #90)"),
            ("settings-integrations-launchbox", "Settings > Integrations, LaunchBox chosen (its switch, #267)"),
            ("settings-integrations-cocoon", "Settings > Integrations, Cocoon FE chosen (#53)"),
            ("settings-integrations-esde", "Settings > Integrations, ES-DE chosen (not installed here: its row greyed)"),
            ("settings-system", "Settings > System"),
            ("help-games", "Help (SELECT): Supported Games, scrolled at one size of text (#133)"),
            ("help", "Help: General"),
        ],
        "script": ["60 SHOT:list-grid"] + VIEW + ["+10 SHOT:list-list"] + press("START") +
                  ["+16 SHOT:settings"] + press("A") + ["+16 SHOT:settings-in-game"] + press("B") +
                  press("RIGHT") + press("A") + ["+16 SHOT:settings-appearance"] + press("DOWN") + press("RIGHT") +
                  ["+10 SHOT:settings-appearance-menus"] + press("B") + press("DOWN") + ["+10 SHOT:settings-appearance-art"] +
                  press("DOWN") + ["+10 SHOT:settings-appearance-logos"] +
                  press("DOWN") + ["+10 SHOT:settings-appearance-achievements"] + press("B") +
                  press("LEFT") + press("DOWN") + press("A") + ["+16 SHOT:settings-screens"] + press("B") +
                  press("RIGHT") + press("A") + ["+16 SHOT:settings-controls", "+4 PTR:1,1,400,600", "+2 PTR:3,1,400,580", "+2 PTR:3,1,400,530", "+10 SHOT:settings-controls-cut", "+4 PTR:2,1,400,530", "+40 -"] + press("B") +
                  press("LEFT") + press("DOWN") + press("A") + ["+16 SHOT:settings-speed"] + press("B") +
                  press("RIGHT") + press("A") + ["+16 SHOT:settings-integrations"] + press("DOWN") + ["+10 SHOT:settings-integrations-sgdb"] +
                  press("DOWN") + ["+10 SHOT:settings-integrations-launchbox"] +
                  press("DOWN") + ["+10 SHOT:settings-integrations-cocoon"] + press("DOWN") + ["+10 SHOT:settings-integrations-esde"] + press("B") +
                  press("DOWN") + press("A") + ["+16 SHOT:settings-system"] + press("B") + press("B") +
                  press("SELECT") + ["+20 SHOT:help-games"] + press("R") + ["+16 SHOT:help"],
    },
    {
        # a game's page (#170): Super Metroid as a first run left it (a quick state, the save made on
        # quit, its achievements from the offline set, a screenshot and a stand-in clip: "before",
        # regress.py's), the dates by a test's clock: the page, a save state chosen, its gallery,
        # Settings for this game and a row with this game's own value there
        "name": "game-page", "game": "sm", "state": "list", "ra_offline": True,
        "before": {"state": "crateria-ship", "script": ["40 HOME+R", "+4 -", "+60 SHOT:before", "+10 QUIT"], "touch": GAME_PAGE_NOW - 3600, "gallery": True},
        "env": {"RETRODS_NOW": str(GAME_PAGE_NOW)},
        "pages": [
            ("game-page", "a game's page: Continue chosen, a save state, the achievements, the buttons (#170)"),
            ("game-page-state", "a game's page, its save state chosen"),
            ("game-achievements", "a game's achievements from its page: the in-game achievements page on the set the game left"),
            ("game-page-gallery", "a game's gallery: a clip and a screenshot, the clip chosen"),
            ("game-settings", "Settings for this game: the pause menu's pages as tabs, Screens' rows"),
            ("game-settings-own", "Settings for this game > Look, Overlays stepped: its Game tag"),
        ],
        "script": ["40 A", "+4 -", "+60 SHOT:game-page"] + press("DOWN") + ["+10 SHOT:game-page-state"] +
                  press("DOWN") + press("A") + ["+16 SHOT:game-achievements"] + press("B") +
                  press("RIGHT") + press("A") + ["+16 SHOT:game-page-gallery"] + press("B") +
                  press("RIGHT") + press("A") + ["+16 SHOT:game-settings"] + press("R") + press("DOWN") + press("A") +
                  ["+16 SHOT:game-settings-own"],
    },
    {
        # (a list longer than the screen: the dock's buttons and pill over
        # the games, #140; "fill_games": placeholder games, look.run's)
        "name": "list-long", "game": "smw", "state": "list", "more_games": True, "fill_games": 12,
        "settings": {"show_all": "1"},
        "pages": [
            ("list-grid-dock", "the game list as a grid longer than the screen: the dock over the tiles"),
            ("list-list-dock", "the game list as names longer than the screen: the dock over the rows"),
            ("list-list-dock-mid", "the names scrolled to the middle: the dock over other rows, the selected one above it"),
        ],
        "script": ["60 SHOT:list-grid-dock"] + VIEW + ["+10 SHOT:list-list-dock"] +
                  [l for _ in range(10) for l in press("DOWN", 3)] + ["+30 SHOT:list-list-dock-mid"],  # (past the logo's change: 120 ms resting, 280 fading, #179)
    },
    {
        # the setup (#81), opened with setup_show and walked with Next: each step's page and the
        # top screen's brand header (Video clips isn't a step on the PC: no encoder)
        "name": "setup", "game": "smw", "state": "list", "settings": {"setup_show": "1"},
        "pages": [
            ("setup-welcome", "the setup's first step: Welcome to RetroDS"),
            ("setup-look", "the setup: Your look (Light/dark mode, Color)"),
            ("setup-games", "the setup: Your games (the folders, the PlayStation BIOS)"),
            ("setup-screen", "the setup: The game's screen (the device's two screens drawn)"),
            ("setup-screen-top", "the setup: The game's screen set to the top (the top screen's key lit, Next not selected)"),
            ("setup-supported", "the setup: Supported Games (Games shown, then the supported games listed)"),
            ("setup-pause", "the setup: The pause menu (its picture on the top screen)"),
            ("setup-art", "the setup: Game art (SteamGridDB's switch, its site, the key)"),
            ("setup-achievements", "the setup: Achievements (Sign in)"),
            ("setup-updates", "the setup: Updates (the warning)"),
            ("setup-done", "the setup's last step: All set (Done)"),
        ],
        "script": ["60 SHOT:setup-welcome"] + press("A") + ["+30 SHOT:setup-look"] + press("A") + ["+30 SHOT:setup-games"] +
                  press("A") + ["+30 SHOT:setup-screen"] + press("UP") + press("RIGHT") + ["+16 SHOT:setup-screen-top"] + press("LEFT") +
                  press("DOWN") + press("A") + ["+30 SHOT:setup-supported"] + press("A") +
                  ["+30 SHOT:setup-pause"] + press("A") + ["+30 SHOT:setup-art"] + press("A") + ["+30 SHOT:setup-achievements"] +
                  press("A") + ["+30 SHOT:setup-updates"] + press("A") + ["+30 SHOT:setup-done"],
    },
    {
        # Settings > Controls > Hotkeys (#164): its own page, the hotkey button's row lit with its note
        "name": "hotkeys", "game": "smw", "state": "list",
        "pages": [("settings-hotkeys", "Settings > Controls > Hotkeys in Settings' design (#157), the hotkey button's row lit (its note beside Back)")],
        "script": ["60 -"] + press("START") + ["+16 -"] + press("DOWN") + press("RIGHT") + press("A") + ["+16 -"] +
                  [l for _ in range(15) for l in press("DOWN", 8)] + press("A") + ["+30 SHOT:settings-hotkeys"],
    },
    {
        # the setup's first page on Android without All files access (setup_files_test=1 on the PC, #81)
        "name": "setup-files", "game": "smw", "state": "list", "settings": {"setup_show": "1", "setup_files_test": "1"},
        "pages": [("setup-files", "the setup's Your files (All files access: Not now, Allow lit)")],
        "script": ["60 SHOT:setup-files"],
    },
    {
        # the console menu (#269): the top screen is black in both themes; the consoles' names (no logos fetched)
        "name": "consoles", "game": "smw", "state": "list", "list_games": {"psx": ["Alpha"], "dc": 3}, "settings": {"open_on": "consoles", "show_all": "1"},
        "env": {"SDL_RENDER_DRIVER": "opengles2"},
        "pages": [("consoles", "the console menu, the second of three chosen, its console in 3D"),
                  ("consoles-dock", "the console menu with its dock chosen: the tile lit less")],
        "script": ["60 -"] + press("RIGHT") + ["+30 SHOT:consoles"] + press("R2") + ["+10 SHOT:consoles-dock"],
    },
    {
        # NFL 2K5 in RetroDX (#128): its tile chosen (green, Beta), then its one-time setup's first page with
        # RetroDX not installed (a stand-in disc in the Xbox folder, a stand-in Duo)
        "name": "retrodx", "game": "smw", "state": "list", "settings": {"rom_dir_xbox": "{xbox}", "library_view": "list"}, "fixed_accent": "retrodx",
        "env": {"RETRODS_DEVICE": "Moorechip|Retroid Pocket Duo|CQ7790S", "RETRODS_TEST_RETRODX": "0 0", "RETRODS_TEST_XBOX_STYLE": "0"},
        "pages": [("retrodx-list", "the list with NFL 2K5 chosen: its tile in RetroDX's green, Beta, its page (Plays in RetroDX)"),
                  ("retrodx-install", "NFL 2K5's setup: Install RetroDX (Beta), Install lit")],
        "script": ["40 -"] + press("R") + ["+20 SHOT:retrodx-list"] + press("A") + ["+30 SHOT:retrodx-install"],
    },
    {
        # the same with RetroDX installed but not set up: the driver, the resolution, the controller style banner
        "name": "retrodx-setup", "game": "smw", "state": "list", "settings": {"rom_dir_xbox": "{xbox}", "library_view": "list"}, "fixed_accent": "retrodx",
        "env": {"RETRODS_DEVICE": "Moorechip|Retroid Pocket Duo|CQ7790S", "RETRODS_TEST_RETRODX": "1 1000", "RETRODS_TEST_XBOX_STYLE": "0"},
        "pages": [("retrodx-driver", "NFL 2K5's setup: Graphics driver (Turnip recommended, chosen)"),
                  ("retrodx-scale", "NFL 2K5's setup: Resolution (3x recommended and chosen)"),
                  ("retrodx-style", "NFL 2K5's setup: Controller style (the owner's banner)"),
                  ("retrodx-folder", "NFL 2K5's setup: Your Xbox games (what Android will ask, the folder), the last page")],
        "script": ["40 -"] + press("R") + ["+20 A", "+4 -", "+30 SHOT:retrodx-driver"] + press("A") + ["+30 SHOT:retrodx-scale"] + press("A") +
                  ["+30 SHOT:retrodx-style"] + press("A") + ["+30 SHOT:retrodx-folder"],
    },
    {
        # Settings > Integrations > RetroDX (#128): its rows, in RetroDX's green
        "name": "retrodx-integrations", "game": "smw", "state": "list", "settings": {"rom_dir_xbox": "{xbox}"}, "fixed_accent": "retrodx",
        "env": {"RETRODS_DEVICE": "Moorechip|Retroid Pocket Duo|CQ7790S", "RETRODS_TEST_RETRODX": "1 1000"},
        "pages": [("retrodx-integrations", "Settings > Integrations, RetroDX (Beta) chosen: its rows, Resolution selected")],
        "script": ["60 START", "+4 -"] + press("DOWN") + press("DOWN") + press("RIGHT") + press("A") + press("DOWN") * 5 +
                  press("RIGHT") + press("DOWN") + ["+16 SHOT:retrodx-integrations"],
    },
    {
        # Settings > Integrations > VMU Pro (#175): its two rows, VMU cards selected
        "name": "vmupro-integrations", "game": "smw", "state": "list",
        "pages": [("vmupro-integrations", "Settings > Integrations, VMU Pro chosen: VMU cards and the VMU Pro's address")],
        "script": ["60 START", "+4 -"] + press("DOWN") + press("DOWN") + press("RIGHT") + press("A") + press("DOWN") * 6 + press("RIGHT") +
                  ["+16 SHOT:vmupro-integrations"],
    },
    {
        # the VMU cards page (#175), opened at start by its test's variable on Code: Veronica: the
        # Duo's card (Flycast's, from the device test: read, never written), the VMU Pro's an empty
        # folder; the save's menu; Delete asking first (Cancel is chosen: nothing is deleted)
        "name": "vmu-cards", "game": "dc", "state": "list",
        "env": {"RETRODS_NOW": "1797721200", "RETRODS_VMUSYNC_GAME": "T1204N",
                "RETRODS_VMUSYNC": "duo={d}/flycast-cards;pro={d}/vmupro-sd-empty;records={d}/vmusync-none.txt;data={d}/vmupro-sd-empty;address=192.168.0.53".format(
                    d=games.game_data("dc"))},
        "pages": [("vmu-cards", "the VMU cards page: the Duo's card and the VMU Pro's as grids, a save chosen, its details on the other screen"),
                  ("vmu-cards-menu", "the VMU cards page, a save's menu: Copy, Move, Delete, Cancel"),
                  ("vmu-cards-delete", "the VMU cards page, Delete asking first")],
        "script": ["60 SHOT:vmu-cards"] + press("A") + ["+16 SHOT:vmu-cards-menu"] + press("DOWN") + press("DOWN") + press("A") +
                  ["+16 SHOT:vmu-cards-delete"] + press("B"),
    },
    {
        # a game on two discs (#259, tools/dc_disc.py's), a VMU card with saves in each disc's folder: what's
        # asked before it starts, and its pause menu's Change disc asking
        "name": "discs", "game": "dc", "state": "list", "env": {"RETRODS_NOW": "1798400000"}, "settings": {"save_dir": "", "game_start_animation": "off"},
        "fill_discs": {"sets": [{"name": "A Two Disc Test", "i": 7, "of": 2, "discs": [1, 2], "cards": {"1": 3, "2": 2}}]},
        "pages": [("disc-cards", "which VMU card a game on two discs uses, asked over the game list (#259)"),
                  ("disc-change", "the pause menu's Change disc, asking (#259)")],
        "script": ["30 X", "+4 -", "+20 SHOT:disc-cards"] + press("A") + ["+60 -"] + press("HOME") + press("DOWN") + press("DOWN") + press("A") +
                  ["+16 SHOT:disc-change"],
    },
    {
        # Resident Evil 2's number on made-up discs (#263): the two discs to choose from, with pictures of a plain color
        "name": "disc-pick", "game": "dc", "state": "list", "env": {"RETRODS_NOW": "1798400000"}, "settings": {"save_dir": "", "game_start_animation": "off"},
        "fill_discs": {"sets": [{"name": "A Resident Evil 2 Test", "i": "T1205N", "of": 2, "discs": [1, 2], "states": {"1": ["auto"]},
                                 "colors": {"1": [200, 60, 60], "2": [60, 90, 200]}}]},
        "pages": [("disc-pick", "Resident Evil 2: Leon's disc or Claire's (#263), Leon's chosen"),
                  ("disc-pick-second", "the same, Claire's chosen")],
        "script": ["30 X", "+4 -", "+20 SHOT:disc-pick"] + press("RIGHT") + ["+16 SHOT:disc-pick-second"],
    },
    {
        # the VMU cards page for the same game: a tab for each disc's card, a save's menu on the one not used
        "name": "discs-vmu-cards", "game": "dc", "state": "list", "settings": {"save_dir": ""},
        "env": {"RETRODS_NOW": "1798400000", "RETRODS_VMUSYNC_GAME": "T0007N",
                "RETRODS_VMUSYNC": "pro={d}/vmupro-sd-empty;records={d}/vmusync-none.txt;data={d}/vmupro-sd-empty;address=192.168.0.53".format(
                    d=games.game_data("dc"))},
        "fill_discs": {"sets": [{"name": "A Two Disc Test", "i": 7, "of": 2, "discs": [1, 2], "cards": {"1": 3, "2": 2}}]},
        "pages": [("vmu-cards-two", "the VMU cards page for a game with two cards on the Duo (#259): the other disc's card, a save's menu")],
        "script": ["60 -"] + press("R2") + press("A") + ["+16 SHOT:vmu-cards-two"],
    },
    {
        "name": "update", "game": "smw", "state": "list", "mock": "update", "paced": True,
        "pages": [("update", "the game list's notice of a new version (tools/update_mock.py): What's new on the top screen, the keys' glyphs on the buttons (#157)")],
        "script": ["240 SHOT:update"],
    },
    {
        # (RETRODS_UPDATE_TEST: the version found shown as downloading, nothing downloaded)
        "name": "update-downloading", "game": "smw", "state": "list", "mock": "update", "paced": True, "env": {"RETRODS_UPDATE_TEST": "downloading"},
        "pages": [("update-downloading", "the update screen downloading: the bar in the player's Color, Cancel (#157)")],
        "script": ["240 SHOT:update-downloading"],
    },
    {
        "name": "settings-updates", "game": "smw", "state": "list",
        "pages": [("settings-updates", "the Updates page from System (#157): Automatic checks and Check now as rows, Back, the brand header on the top screen")],
        "script": ["60 -"] + press("START") + ["+16 -"] + press("DOWN") + press("DOWN") + press("DOWN") + press("RIGHT") + press("A") + ["+16 -"] +
                  press("DOWN") + press("A") + ["+30 SHOT:settings-updates"],
    },
    {
        # Settings > Controls > Map Buttons (#157), with a stand-in controller (RETRODS_MAPPER_TEST) and a touch panel
        # (touch_device: the path isn't there, so nothing is read) for Skip this button
        "name": "map-buttons", "game": "smw", "state": "list", "paced": True, "env": {"RETRODS_MAPPER_TEST": "1"},
        "settings": {"touch_device": "/nonexistent/touch-for-tests"},
        "pages": [("settings-map-buttons", "Settings > Controls > Map Buttons (the row under Left stick as D-pad): Map all buttons, then each button as a row with what it's mapped to"),
                  ("map-buttons-one", "Map Buttons: Up asked for alone, its row lit, the brand header asking on the top screen"),
                  ("map-buttons-all", "Map Buttons: Map all buttons, one button a page (Back, Skip this button)")],
        "script": ["60 -"] + press("START") + ["+16 -"] + press("DOWN") + press("RIGHT") + press("A") + ["+16 -"] +
                  press("DOWN", 8) + press("A") + ["+40 SHOT:settings-map-buttons"] +
                  ["+20 DOWN", "+6 -", "+20 A", "+6 -", "+30 SHOT:map-buttons-one", "+20 LEFT", "+6 -", "+30 -",
                   "+20 UP", "+6 -", "+20 A", "+6 -", "+30 SHOT:map-buttons-all"],
    },
    {
        # the folder picker (Linux: Settings > System > RetroArch's state folder), opened in the repository's tests/
        # (HOME: no folder of the PC's own in the pictures)
        "name": "folder-picker", "game": "smw", "state": "list", "env": {"HOME": os.path.join(REPO, "tests")},
        "pages": [("folder-picker", "the folder picker in Settings' design (#157): the folders as rows, Back, Use this folder lit")],
        "script": ["60 -"] + press("START") + ["+16 -"] + press("DOWN") + press("DOWN") + press("DOWN") + press("RIGHT") + press("A") + ["+16 -"] +
                  press("DOWN") + press("DOWN") + press("RIGHT") + press("A") + ["+30 SHOT:folder-picker"],
    },
    {
        "name": "pause", "game": "smw", "state": "harness-file1-overworld", "mock": "ra", "cheats": True, "paced": True,
        "pages": [
            ("ra-loaded", "RetroAchievements' notice as the game's set loads (tools/ra_mock.py)"),
            ("ra-notice", "a RetroAchievements notice (RA_NOTE)"),
            ("pause-game", "the pause menu, Compact: the Game page, Resume selected"),
            ("pause-slot", "Compact: the save slot's card selected"),
            ("pause-confirm", "Compact: Restart game asking first, in amber"),
            ("pause-this-game", "the This game page (Super Mario World's settings)"),
            ("pause-screens", "the Screens page"),
            ("pause-bar", "the Screens page with the This game / All games bar selected"),
            ("pause-bar-keys", "the bar after R2: All games lit, its grey L2 and R2 keys at its ends, L1 and R1 in the accent (#123)"),
            ("pause-look", "the Look page"),
            ("pause-controls", "the Controls page"),
            ("pause-fast-forward", "the Fast forward page"),
            ("pause-system", "the System page"),
            ("cheats", "the cheats list (a test .cht with three)"),
            ("screenshot-card", "Take screenshot's card: the picture, Cancel and Save"),
            ("notice", "the app's notice over the game (Screenshot deleted)"),
        ],
        # (RA_NOTE after the set-loaded notice has gone: 4.5 s, 270 ticks on the exact clock, from about tick 40)
        "script": ["50 SHOT:ra-loaded", "340 RA_NOTE", "+30 SHOT:ra-notice", "+200 HOME", "+4 -", "+20 SHOT:pause-game"] +
                  press("DOWN") + press("A") + ["+10 SHOT:pause-confirm"] + press("UP") +
                  press("LEFT") + ["+10 SHOT:pause-slot"] + press("R") + ["+16 SHOT:pause-this-game"] +
                  press("R") + ["+16 SHOT:pause-screens"] + press("UP") + ["+10 SHOT:pause-bar"] +
                  press("R2") + ["+10 SHOT:pause-bar-keys"] + press("L2") +
                  press("R") + ["+16 SHOT:pause-look"] + press("R") + ["+16 SHOT:pause-controls"] +
                  press("R") + ["+16 SHOT:pause-fast-forward"] + press("R") + ["+16 SHOT:pause-system"] +
                  press("B") + ["+10 HOME", "+4 -", "+20 -"] +
                  press("DOWN") + press("DOWN") + press("A") + ["+20 SHOT:cheats"] + press("B") +
                  press("DOWN") + press("A") + ["+40 SHOT:screenshot-card"] + press("B") + ["+20 SHOT:notice"],
    },
    {
        "name": "gallery", "game": "smw", "state": "harness-file1-overworld", "mock": "ra",
        "settings": {"pause_menu": "gallery"},
        "pages": [
            ("gallery-game", "the pause menu, Gallery: the Game page, Resume selected"),
            ("gallery-slot", "Gallery: Save to Slot 0 selected"),
            ("gallery-buttons", "Gallery: a round button selected (Screenshot)"),
            ("ra-list", "the achievements list (Achievements, tools/ra_mock.py's set)"),
        ],
        "script": ["200 HOME", "+4 -", "+20 SHOT:gallery-game"] + press("DOWN") + press("DOWN") +
                  ["+10 SHOT:gallery-slot"] + press("DOWN") + ["+10 SHOT:gallery-buttons"] +
                  press("RIGHT") + press("A") + ["+30 SHOT:ra-list"],
    },
    # RetroAchievements' notices and achievements page (#84): offline, Super
    # Metroid's set (its base set and the Bonus subset) and badges
    {
        "name": "ra-page", "game": "smw", "state": "harness-file1-overworld", "ra_offline": True,
        "pages": [
            ("ra-page-list", "the achievements page, List: the first selected, the second screen its detail and the set's latest unlocks"),
            ("ra-page-subset", "List: the Bonus subset chosen (R2), the third selected"),
            ("ra-page-sorted", "List: Locked (R1 twice), sorted by points (Y)"),
        ],
        "script": ["200 HOME", "+4 -", "+16 -"] + press("DOWN") + press("DOWN") + press("DOWN") + press("A") + ["+30 SHOT:ra-page-list"] + press("R2") + press("DOWN") + press("DOWN") +
                  ["+10 SHOT:ra-page-subset"] + press("L2") + press("R") + press("R") + press("Y") + press("Y") + ["+10 SHOT:ra-page-sorted"],
    },
    {
        "name": "ra-grid", "game": "smw", "state": "harness-file1-overworld", "ra_offline": True,
        "settings": {"ra_page": "grid"},
        "pages": [
            ("ra-page-grid", "the achievements page, Grid: the first selected, its detail bar; the second screen the set"),
            ("ra-page-grid-card", "Grid: the selected one as a card (A)"),
        ],
        "script": ["200 HOME", "+4 -", "+16 -"] + press("DOWN") + press("DOWN") + press("DOWN") + press("A") + ["+30 SHOT:ra-page-grid"] + press("A") + ["+10 SHOT:ra-page-grid-card"],
    },
    {
        "name": "ra-signed-out", "game": "smw", "state": "harness-file1-overworld", "ra_offline": "signed_out",
        "pages": [
            ("ra-page-signed-out", "the achievements page signed out: Open Integrations"),
            ("ra-page-signed-out-ask", "signed out: Open Integrations asking first (Close game?, in amber)"),
        ],
        "script": ["200 HOME", "+4 -", "+16 -"] + press("DOWN") + press("DOWN") + press("DOWN") + press("A") + ["+30 SHOT:ra-page-signed-out"] + press("A") + ["+10 SHOT:ra-page-signed-out-ask"],
    },
    {
        "name": "ra-notice-card", "game": "smw", "state": "harness-file1-overworld", "ra_offline": True,
        "settings": {"ra_banner_style": "card", "ra_banner_position": "top_center"},
        "env": {"RETRODS_RA_NOTE_SET": "6583"},   # (the Bonus subset)
        "pages": [
            ("ra-notice-card", "a notice, Card at the top center: an unlock"),
            ("ra-notice-card-subset", "Card: a subset completed (Bonus)"),
        ],
        "script": ["300 RA_NOTE:unlock", "+20 SHOT:ra-notice-card", "+10 RA_NOTE:done", "+20 SHOT:ra-notice-card-subset"],
    },
    {
        "name": "ra-notice-pill", "game": "smw", "state": "harness-file1-overworld", "ra_offline": True,
        "settings": {"ra_banner_style": "pill", "ra_banner_position": "bottom_left"},
        "pages": [("ra-notice-pill", "a notice, Pill, at the bottom left: an unlock")],
        "script": ["300 RA_NOTE:unlock", "+20 SHOT:ra-notice-pill"],
    },
    {
        "name": "ra-notice-corner", "game": "smw", "state": "harness-file1-overworld", "ra_offline": True,
        "pages": [
            ("ra-notice-corner", "a notice, Corner card at the top right (the defaults): an unlock, the set's progress"),
            ("ra-notice-corner-note", "Corner card: a status note (the sign-in)"),
        ],
        "script": ["300 RA_NOTE:unlock", "+20 SHOT:ra-notice-corner", "+10 RA_NOTE:note", "+20 SHOT:ra-notice-corner-note"],
    },
]


def pages():
    return [(p, r) for r in RUNS for p in r["pages"]]


# ------------------------------------------------------------------ colour

def lin(c):
    c = np.asarray(c, dtype=np.float64) / 255.0
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def lum(c):
    l = lin(c)
    return float(0.2126 * l[..., 0] + 0.7152 * l[..., 1] + 0.0722 * l[..., 2])


def ratio(a, b):
    la, lb = lum(a), lum(b)
    return (max(la, lb) + 0.05) / (min(la, lb) + 0.05)


def lab(c):
    l = lin(c)
    x = (0.4124 * l[0] + 0.3576 * l[1] + 0.1805 * l[2]) / 0.95047
    y = (0.2126 * l[0] + 0.7152 * l[1] + 0.0722 * l[2])
    z = (0.0193 * l[0] + 0.1192 * l[1] + 0.9505 * l[2]) / 1.08883
    f = lambda t: t ** (1 / 3) if t > 0.008856 else 7.787 * t + 16 / 116
    return (116 * f(y) - 16, 500 * (f(x) - f(y)), 200 * (f(y) - f(z)))


def delta_e(a, b):
    return float(np.linalg.norm(np.subtract(lab(a), lab(b))))


def saturated(c):
    h, l, s = colorsys.rgb_to_hls(*(v / 255.0 for v in c[:3]))
    return s > 0.35 and 0.12 < l < 0.92


# ------------------------------------------------------------------ the app's notes

def parse_draws(path):
    """(theme, {screen: (x, y, w, h)}, [item]) from a .draws file"""
    theme, screens, items = None, {}, []
    for line in open(path, encoding="utf-8", errors="replace"):
        line = line.rstrip("\n")
        if line.startswith("theme "):
            theme = line[6:]
            continue
        if line.startswith("screen "):
            s, x, y, w, h = (int(v) for v in line.split()[1:6])
            screens[s] = (x, y, w, h)
            continue
        p = line.split(" ", 13)
        if len(p) < 13:
            continue
        items.append({"kind": p[0], "screen": int(p[1]), "rect": tuple(int(v) for v in p[2:6]),
                      "color": tuple(int(v) for v in p[6:10]), "state": int(p[10]), "size": int(p[11]),
                      "inactive": p[12] == "1", "text": p[13] if len(p) > 13 else ""})
    return theme, screens, items


def window_rect(item, screens):
    """the item's rect in the window's pixels, clipped to its screen: (x0, y0, x1, y1) or None"""
    sx, sy, sw, sh = screens[item["screen"]]
    x, y, w, h = item["rect"]
    x0, y0, x1, y1 = max(x, 0), max(y, 0), min(x + w, sw), min(y + h, sh)
    if x1 - x0 < 2 or y1 - y0 < 2:
        return None
    return (sx + x0, sy + y0, sx + x1, sy + y1)


def ring(px, item, screens, inner, width):
    """the pixels of a ring round the item: from `inner` outside its rect, `width` thick, inside its screen"""
    sx, sy, sw, sh = screens[item["screen"]]
    x, y, w, h = item["rect"]
    ox0, oy0 = max(x - inner - width, 0), max(y - inner - width, 0)
    ox1, oy1 = min(x + w + inner + width, sw), min(y + h + inner + width, sh)
    if ox1 <= ox0 or oy1 <= oy0:
        return np.zeros((0, 3))
    block = px[sy + oy0:sy + oy1, sx + ox0:sx + ox1].reshape(-1, 3)
    yy, xx = np.mgrid[oy0:oy1, ox0:ox1]
    inside = (xx >= x - inner) & (xx < x + w + inner) & (yy >= y - inner) & (yy < y + h + inner)
    return block[~inside.reshape(-1)]


def dilate(m, n):
    """a mask grown by n pixels (a square)"""
    out = m.copy()
    for _ in range(n):
        g = out.copy()
        g[1:] |= out[:-1]
        g[:-1] |= out[1:]
        g[:, 1:] |= out[:, :-1]
        g[:, :-1] |= out[:, 1:]
        out = g
    return out


def measure_text(px, item, screens):
    """{"ratio", "need", "fg", "bg"} or None (not in the picture). The
    background is what is right beside the letters (an outline or a shadow
    round them counts, as WCAG has it), or, when the letters can't be told
    from it, the middle colour of a ring round the text."""
    r = window_rect(item, screens)
    if not r:
        return None
    x, y, w, h = item["rect"]
    size = h if item["kind"] != "i" else min(w, h)
    bg_px = ring(px, item, screens, max(2, size * 2 // 5), max(2, size // 4))
    if len(bg_px) < 8:
        return None
    bg = np.median(bg_px, axis=0)
    c = np.array(item["color"][:3], dtype=np.float64)
    a = item["color"][3] / 255.0
    fg = c * a + bg * (1 - a)
    inner = px[r[1]:r[3], r[0]:r[2]].reshape(-1, 3).astype(np.float64)
    seen = np.mean(np.linalg.norm(inner - fg, axis=1) < 40)
    if seen < 0.03:
        return None
    # beside the letters: a band a little way out from their strokes
    sx, sy, sw, sh = screens[item["screen"]]
    pad = max(3, size // 3)
    x0, y0 = max(x - pad, 0), max(y - pad, 0)
    x1, y1 = min(x + w + pad, sw), min(y + h + pad, sh)
    area = px[sy + y0:sy + y1, sx + x0:sx + x1].astype(np.float64)
    strokes = np.linalg.norm(area - fg, axis=2) < 40
    if 0 < strokes.mean() < 0.6:
        a1 = max(1, size // 12)
        band = dilate(strokes, a1 + max(2, size // 8)) & ~dilate(strokes, a1)
        if band.sum() >= 10:
            bg = np.median(area[band], axis=0)
            fg = c * a + bg * (1 - a)
    need = ICON if item["kind"] == "i" or item["text"].strip() in GLYPHS else TEXT
    return {"ratio": ratio(fg, bg), "need": need, "fg": tuple(int(v) for v in fg), "bg": tuple(int(v) for v in bg)}


def face(px, item, screens):
    """a key's or surface's middle colour, from the picture: its rect's inner half (text mostly avoided by the median)"""
    r = window_rect(item, screens)
    if not r:
        return None
    x0, y0, x1, y1 = r
    w, h = x1 - x0, y1 - y0
    block = px[y0 + h // 4:y1 - h // 4, x0 + w // 8:x1 - w // 8].reshape(-1, 3)
    if not len(block):
        return None
    return tuple(int(v) for v in np.median(block, axis=0))


def rim(px, item, screens):
    """a key's colour just inside its left and right edges, halfway up: past a game's logo that fills its tile"""
    r = window_rect(item, screens)
    if not r:
        return None
    x0, y0, x1, y1 = r
    w, h = x1 - x0, y1 - y0
    a, b = max(2, w // 50), max(4, w // 20)
    rows = px[y0 + h // 4:y1 - h // 4]
    block = np.concatenate([rows[:, x0 + a:x0 + b], rows[:, x1 - b:x1 - a]], axis=1).reshape(-1, 3)
    return tuple(int(v) for v in np.median(block, axis=0)) if len(block) else None


SURFACES = "fpgk"
# text that is a sign, not words (a row's arrows): held to the icons' floor
GLYPHS = {"\u2039", "\u203a", "<", ">", "\u2190", "\u2192"}


def surface(item, screens):
    """a surface big enough to count: over 1 % of its screen, mostly opaque"""
    if item["kind"] not in SURFACES:
        return False
    sw, sh = screens[item["screen"]][2:]
    x, y, w, h = item["rect"]
    return w * h >= 0.01 * sw * sh and item["color"][3] >= 160


def is_dim(c):
    return c[0] == c[1] == c[2] == 0


def covers(a, b):
    """rect a holds rect b"""
    return a[0] <= b[0] and a[1] <= b[1] and a[0] + a[2] >= b[0] + b[2] and a[1] + a[3] >= b[1] + b[3]


def uncovered(items):
    """the items no later opaque surface (a panel, key, group or fill) on their screen covers, nor a later
    dark layer ("d": glass, as the game list's dock over its rows, #140)"""
    out = []
    for i, it in enumerate(items):
        hid = False
        for later in items[i + 1:]:
            if later["screen"] == it["screen"] and later["kind"] in SURFACES + "d" and later["color"][3] >= 200 and \
                    later["rect"] != it["rect"] and covers(later["rect"], it["rect"]):
                hid = True
                break
        if not hid:
            out.append(it)
    return out


def check_shot(png_window, draws_path):
    """one page in one combination: (failures [str], measures {...}, items)"""
    theme, screens, all_items = parse_draws(draws_path)
    items = uncovered(all_items)
    px = np.asarray(png_window.convert("RGB"))
    fails, texts = [], []
    for it in items:
        if it["kind"] not in "tli" or it["screen"] not in screens:
            continue
        if it["kind"] in "tl" and not it["text"].strip() or it["inactive"]:
            continue   # (greyed out: WCAG leaves inactive controls out; ui_inactive)
        if it["color"][3] < 128:
            continue   # (a shadow or glow under text, not text to read)
        m = measure_text(px, it, screens)
        if not m:
            continue
        texts.append((it, m))
        if m["ratio"] + 1e-6 < m["need"]:
            what = "icon %d" % it["state"] if it["kind"] == "i" else "'%s'" % it["text"][:48]
            fails.append("contrast %.2f:1 < %.1f: %s, %s on %s (screen %d at %d,%d)" % (
                m["ratio"], m["need"], what, "#%02x%02x%02x" % m["fg"], "#%02x%02x%02x" % m["bg"], it["screen"], it["rect"][0], it["rect"][1]))
    # the selected key against the plain ones, per screen
    for s in screens:
        keys = [k for k in items if k["kind"] == "k" and k["screen"] == s]
        sel = [k for k in keys if k["state"] in (1, 5)]          # KEY_SEL, KEY_WARN
        plain = [k for k in keys if k["state"] in (0, 4)]        # KEY_PLAIN, KEY_FLAT
        for k in sel:
            f = face(px, k, screens)
            if not f:
                continue
            for p in plain:
                g = face(px, p, screens)
                if not g:
                    continue
                e, o = rim(px, k, screens), rim(px, p, screens)   # (alike by its middle and its edge: a logo in it can have the color, #194)
                if ratio(f, g) < SELECTED and delta_e(f, g) < SELECTED_DE and not (e and o and (ratio(e, o) >= SELECTED or delta_e(e, o) >= SELECTED_DE)):
                    fails.append("selected not told apart: the key at %d,%d (%s) against the one at %d,%d (%s): %.2f:1, difference %.0f" % (
                        k["rect"][0], k["rect"][1], "#%02x%02x%02x" % f, p["rect"][0], p["rect"][1], "#%02x%02x%02x" % g, ratio(f, g), delta_e(f, g)))
                    break
    return fails, {"texts": len(texts), "theme": theme}, items, screens, px


def item_key(it, n):
    return (it["kind"], it["screen"], it["rect"], it["text"], n)


def keyed(items):
    seen, out = {}, {}
    for it in items:
        k = (it["kind"], it["screen"], it["rect"], it["text"])
        n = seen.get(k, 0)
        seen[k] = n + 1
        out[item_key(it, n)] = it
    return out


def check_fixed(by_combo, screens_of, px_of):
    """across the combinations of one page: [str] failures (fixed colours)"""
    fails = []
    def measured(combo, it):
        # (a key's or panel's glass is drawn from a base colour the theme
        # turns: what shows is measured; a fill is the colour it was given)
        if it["kind"] in "pgk":
            return face(px_of[combo], it, screens_of[combo])
        return it["color"][:3]
    # the same in light and dark: surfaces
    for a in ACCENTS:
        d, l = by_combo.get("dark-" + a), by_combo.get("light-" + a)
        if d is None or l is None:
            continue
        for k, it in d.items():
            if k not in l or not surface(it, screens_of["dark-" + a]) or is_dim(it["color"]):
                continue
            if it["kind"] == "k" and it["state"] in (1, 2, 5):
                continue   # (selected, lit or asking: the accent or the amber, in either theme)
            others = [by_combo.get("dark-" + b, {}).get(k) for b in ACCENTS if b != a]
            if any(x is not None and x["color"][:3] != it["color"][:3] for x in others):
                continue   # (the accent itself: it changes with Color, as it should)
            cd, cl = measured("dark-" + a, it), measured("light-" + a, l[k])
            if cd is None or cl is None or tuple(it["color"][:3]) in OWN:
                continue
            if delta_e(cd, cl) < 6:
                fails.append("the same in light and dark (%s): a %s at %d,%d %dx%d on screen %d, #%02x%02x%02x" % (
                    a, {"f": "fill", "p": "panel", "g": "group", "k": "key"}[it["kind"]], it["rect"][0], it["rect"][1],
                    it["rect"][2], it["rect"][3], it["screen"], *cd))
                break
    # the same in all seven colours, where the accent should be
    for t in THEMES:
        runs = [by_combo.get("%s-%s" % (t, a)) for a in ACCENTS]
        if any(r is None for r in runs):
            continue
        first = runs[0]
        for k, it in first.items():
            if it["kind"] not in "tli" + SURFACES or it["kind"] == "k" and it["state"] not in (1, 2):
                continue
            c = tuple(it["color"][:3])
            if not saturated(c) or c in OWN or it["color"][3] < 160:
                continue
            if all(k in r and tuple(r[k]["color"][:3]) == c for r in runs[1:]):
                what = "'%s'" % it["text"][:40] if it["kind"] in "tl" else {"i": "icon", "f": "fill", "p": "panel", "g": "group", "k": "key"}[it["kind"]]
                fails.append("the same in all seven colours (%s): %s at %d,%d on screen %d, #%02x%02x%02x" % (
                    t, what, it["rect"][0], it["rect"][1], it["screen"], *c))
    return fails


# ------------------------------------------------------------------ running

def free_port():
    with socket.socket() as sk:
        sk.bind(("127.0.0.1", 0))
        return sk.getsockname()[1]


def start_mock(kind, work, notes=None, more=()):
    """a stand-in server (kind: "ra" or "update"; notes: the release notes to send, a file; more: update_mock.py's other options): (process, settings)"""
    port = free_port()
    if kind == "ra":
        cmd = [sys.executable, os.path.join(REPO, "tools", "ra_mock.py"), "--mode", "supported", "--port", str(port)]
        settings = {"ra_host": "http://127.0.0.1:%d" % port, "ra_username": "Test", "ra_password": "x"}
    else:
        z = os.path.join(work, "release.zip")
        with zipfile.ZipFile(z, "w") as f:
            f.writestr("readme.txt", "a stand-in release")
        cmd = [sys.executable, os.path.join(REPO, "tools", "update_mock.py"), "--zip", z, "--version", "99.0.0", "--port", str(port)]
        if notes:
            cmd += ["--notes", notes]
        cmd += more
        settings = {"update_check": 1, "update_url": "http://127.0.0.1:%d/repos/iosue-iulianus/retro-ds/releases/latest" % port}
    srv = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(50):
        try:
            socket.create_connection(("127.0.0.1", port), timeout=0.2).close()
            break
        except OSError:
            time.sleep(0.1)
    return srv, settings


# One combination's picture to the next: the THEME: line, then the picture
# two ticks later (glass keys and text are made again as they're drawn); 14
# of them fit inside a notice's few seconds. Each catches the selected key's
# breathing glow (outside the key) at another moment: measured on the same
# moment (a whole breath, 144 ticks, apart) the pictures were the same as
# fresh starts' to the pixel, but one page took 283 s instead of 36 (#87,
# host), and the measures read a key's face and the text on it, not its glow
STEP, SETTLE = 4, 2


def run_combos(run, want):
    """the combinations a run's pages are checked in: those wanted, or for a run in a fixed
    colour (fixed_accent: RetroDX's own green, retrodx, on NFL 2K5's pages, the owner's, #128) that colour
    in each theme wanted; the seven-colours rule then has nothing to compare"""
    fixed = run.get("fixed_accent")
    if not fixed:
        return want
    return ["%s-%s" % (t, fixed) for t in THEMES if any(c.startswith(t + "-") for c in want)]


def page_script(run, page, combos):
    """the run's script up to the page's picture, the other pictures left out,
    then the page in each combination: [(tick, what)] with ticks counted
    from the start, shots named after their combination"""
    lines, tick = [], 0
    for ln in run["script"]:
        t, what = ln.split(None, 1)
        tick = tick + int(t[1:]) if t.startswith("+") else int(t)
        if what == "SHOT:" + page:
            out = lines + [(tick, "SHOT:" + combos[0])]
            for i, c in enumerate(combos[1:], 1):
                out += [(tick + i * STEP - SETTLE, "THEME:" + c), (tick + i * STEP, "SHOT:" + c)]
            return out
        if not what.startswith("SHOT:"):
            lines.append((tick, what))
    raise SystemExit("theme check: run %s has no SHOT:%s" % (run["name"], page))


def run_page(run, page, combos, out, work, logos=None):
    """one start of the app for a page: its pictures in every combination"""
    theme, accent = combos[0].split("-")
    settings = {"theme": theme, "accent": accent}
    settings.update(run.get("settings", {}))
    if run.get("cheats"):
        d = os.path.join(work, "cheats-" + page)
        os.makedirs(d, exist_ok=True)
        with open(os.path.join(d, "Super Mario World (USA).cht"), "w") as f:
            f.write(CHEATS)
        settings["cheat_dir"] = d
    extra = []
    if run.get("more_games"):
        extra = [r for r in (games.rom(t) for t in ("sm", "alttp", "yi", "ff6")) if r]
    srv = None
    if run.get("mock"):
        srv, more = start_mock(run["mock"], work)
        settings.update(more)
    try:
        script = "\n".join("%d %s" % tw for tw in page_script(run, page, combos))
        env = {"RETRODS_THEME_AUDIT": "1"}
        if run.get("ra_offline"):
            # (RetroAchievements offline: Super Metroid's set and badges, games.ra_offline_env; #84)
            env.update(games.ra_offline_env(signed_out=run["ra_offline"] == "signed_out"))
        env.update(run.get("env", {}))
        home = None
        if run.get("before"):
            # (an earlier start of the app in the same RetroDS folder, as a case's "before": what it
            # left is what the page shows; regress.before_files: its gallery, its files' dates)
            b = run["before"]
            home = os.path.join(work, "home-" + page)
            shutil.rmtree(home, ignore_errors=True)
            look.run(run["game"], b["state"], "\n".join(b["script"]), out=os.path.join(work, "before-" + page), env_extra=env, logos=logos, home=home)
            regress.before_files(run, b, home, os.path.join(work, "before-" + page))
        r = look.run(run["game"], run["state"], script, out=os.path.join(out, "pages", page), settings=settings,
                     paced=run.get("paced", False), env_extra=env, extra_roms=extra, timeout=300,
                     logos=logos, fill_games=run.get("fill_games", 0), home=home, fill_discs=run.get("fill_discs"), list_games=run.get("list_games"))
    finally:
        if srv:
            srv.terminate()
    return r


def contact_sheet(page, shots, path):
    """the 14 combinations side by side: dark on the first row, light on the second, the colours across"""
    tw = 330
    tiles = {}
    for combo, w in shots.items():
        h = look.held(w, 1)
        tiles[combo] = h.resize((tw, round(h.height * tw / h.width)), Image.LANCZOS)
    if not tiles:
        return
    th = next(iter(tiles.values())).height
    lab_h = 18
    # (a run in a fixed colour has its own two: dark then light, one column)
    order = COMBOS if any(c in COMBOS for c in tiles) else ["%s-%s" % (t, c.split("-", 1)[1]) for t in THEMES for c in tiles if c.startswith("dark-")]
    cols = len(ACCENTS) if order is COMBOS else 1
    sheet = Image.new("RGB", (cols * (tw + 6) + 6, 2 * (th + lab_h + 6) + 30), (60, 60, 66))
    d = ImageDraw.Draw(sheet)
    d.text((6, 8), page, fill=(255, 255, 255))
    for i, combo in enumerate(order):
        t = tiles.get(combo)
        x, y = 6 + (i % cols) * (tw + 6), 30 + (i // cols) * (th + lab_h + 6)
        if t:
            sheet.paste(t, (x, y))
        d.text((x + 2, y + th + 3), combo, fill=(255, 255, 255))
    sheet.save(path)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", nargs="?", default="")
    ap.add_argument("--pages", default="*", help="page names or globs, ',' between")
    ap.add_argument("--combos", default="*", help="combinations (dark-red ...) or globs, ',' between")
    ap.add_argument("--out", default=os.path.join(REPO, "build", "themes"))
    ap.add_argument("-j", "--jobs", dest="j", type=int, default=max(1, (os.cpu_count() or 2) - 1),
                    help="runs side by side (default: the cores less one; #94: 575 s at 6, 378 s at 11 on 12, host)")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--json")
    ap.add_argument("--write-known", metavar="ISSUE", help="record every new finding of this run in tests/theme-known.json under ISSUE (#N); "
                    "a run of every page in all 14 also takes off what it no longer finds")
    a = ap.parse_args(argv)
    if a.what == "test":
        return self_test()
    if a.list:
        for (name, what), run in pages():
            print("%-22s %s  (run %s)" % (name, what, run["name"]))
        return 0
    if not os.path.exists(look.APP):
        sys.exit("no %s: run make" % look.APP)
    want_pages = [p.strip() for p in a.pages.split(",")]
    want_combos = [c for c in COMBOS if any(fnmatch.fnmatch(c, p.strip()) for p in a.combos.split(","))]
    if not want_combos:
        sys.exit("theme check: no combination matches %s" % a.combos)
    if not games.rom("smw"):
        print("theme check: no Super Mario World (USA) ROM here (tools/games.py): skipped")
        return 0
    shutil.rmtree(a.out, ignore_errors=True)
    os.makedirs(os.path.join(a.out, "sheets"))
    work = tempfile.mkdtemp(prefix="themes-")
    t0 = time.time()
    # (one start per page, the pages side by side; the longest scripts first)
    jobs = [(name, run) for (name, _), run in pages() if any(fnmatch.fnmatch(name, w) for w in want_pages)]
    jobs.sort(key=lambda j: -len(page_script(j[1], j[0], run_combos(j[1], want_combos))))
    # (the games' logos as the suite keeps them, made once: a game list page
    # with none yet made them in every start, about 56 s of CPU each, #87)
    logos = regress.logo_cache()
    per_page = {}
    first = [j for j in jobs if j[1].get("more_games")][:1] if not os.listdir(logos) else []
    for name, run in first:
        per_page[name] = run_page(run, name, run_combos(run, want_combos), a.out, work, logos)
    with ThreadPoolExecutor(a.j) as ex:
        per_page.update(ex.map(lambda j: (j[0], run_page(j[1], j[0], run_combos(j[1], want_combos), a.out, work, logos)),
                               [j for j in jobs if j not in first]))
    shutil.rmtree(work, ignore_errors=True)
    known = load_known()
    report, failed, summary, found = [], [], {}, set()
    for (name, what), run in pages():
        if name not in per_page:
            continue
        r = per_page[name]
        shots, by_combo, screens_of, px_of, fails = {}, {}, {}, {}, []
        for combo in run_combos(run, want_combos):
            w = r["windows"].get(combo)
            dp = os.path.join(r["out"], combo + ".bmp.draws")
            if w is None or not os.path.exists(dp):
                fails.append("%s: no picture (the app stopped early? %s/retrods.log)" % (combo, r["out"]))
                continue
            shots[combo] = w
            mark = MARKS.get(name)
            if mark and not any(l.rstrip("\n").endswith(" " + mark) for l in open(dp, encoding="utf-8", errors="replace")):
                fails.append("%s: the page isn't there ('%s' wasn't drawn): %s" % (combo, mark, os.path.join(r["out"], combo + ".png")))
            f, info, items, screens, px = check_shot(w, dp)
            fails += ["%s: %s" % (combo, x) for x in f]
            by_combo[combo], screens_of[combo], px_of[combo] = keyed(items), screens, px
        fails += check_fixed(by_combo, screens_of, px_of)
        contact_sheet(name, shots, os.path.join(a.out, "sheets", name + ".png"))
        new, old = [], []
        for x in fails:
            sg = signature(name, x)
            found.add(sg)
            # (a page that didn't open is never a known finding)
            (old if sg in known and "isn't there" not in x and "no picture" not in x else new).append(x)
        summary[name] = {"what": what, "new": new, "known": old}
        lines = ["  " + x for x in new] + ["  known (%s): %s" % (known[signature(name, x)], x) for x in old]
        report.append("== %s: %s\n%s" % (name, what, "\n".join(lines) if lines else "  passed"))
        if new:
            failed.append(name)
    with open(os.path.join(a.out, "report.txt"), "w") as f:
        f.write("\n".join(report) + "\n")
    if a.json:
        json.dump(summary, open(a.json, "w"), indent=1)
    if a.write_known:
        data = json.load(open(KNOWN_FILE)) if os.path.exists(KNOWN_FILE) else {}
        data.setdefault("about", "tools/theme_check.py's findings known and left for an issue to fix (#86): reported, not failing")
        data.setdefault("known", {})
        # (a run of every page in all 14: what it no longer finds comes off, under any issue)
        if len(want_combos) == len(COMBOS) and want_pages == ["*"]:
            for iss in list(data["known"]):
                data["known"][iss] = [sg for sg in data["known"][iss] if sg in found]
                if not data["known"][iss]:
                    del data["known"][iss]
        have = {sg for sigs in data["known"].values() for sg in sigs}
        add = sorted(sg for sg in found if sg not in have and "isn't there" not in sg and "no picture" not in sg)
        if add:
            data["known"].setdefault(a.write_known, [])
            data["known"][a.write_known] += add
        with open(KNOWN_FILE, "w") as f:
            json.dump(data, f, indent=1, ensure_ascii=False)
            f.write("\n")
        print("theme check: %d findings recorded under %s in %s" % (len(add), a.write_known, KNOWN_FILE))
        return 0
    n = len(summary)
    print("\n".join(report))
    print()
    nk = sum(len(v["known"]) for v in summary.values())
    print("theme check: %d of %d pages passed in %d combinations, %d known findings (%.0f s, host); sheets: %s" % (
        n - len(failed), n, len(want_combos), nk, time.time() - t0, os.path.join(a.out, "sheets")))
    ran = set(summary)
    # (a finding across the combinations is only judged when all 14 ran)
    gone = sorted(sg for sg in known if sg.split(": ")[0] in ran and sg not in found and
                  (sg.split(": ")[1] in want_combos or len(want_combos) == len(COMBOS)))
    for sg in gone:
        print("no longer found, take it off tests/theme-known.json: %s" % sg)
    for p in failed:
        print("FAILED: %s" % p)
    return 1 if failed else 0


# ------------------------------------------------------------------ self-test

def self_test():
    """the measures on made-up pictures and notes: no app, no ROM"""
    fails = 0
    def ok(name, got, want):
        nonlocal fails
        good = got == want
        fails += not good
        print("%s %s%s" % ("ok  " if good else "FAIL", name, "" if good else ": got %r, wanted %r" % (got, want)))
    ok("white on black is 21:1", round(ratio((255, 255, 255), (0, 0, 0)), 1), 21.0)
    ok("#777 on white is 4.48:1", round(ratio((119, 119, 119), (255, 255, 255)), 2), 4.48)
    ok("red is saturated", saturated((224, 13, 29)), True)
    ok("grey isn't", saturated((140, 140, 172)), False)
    tmp = tempfile.mkdtemp(prefix="theme-test-")
    try:
        # a 200x100 screen: grey text on dark grey (2.1:1, fails), white text
        # on black (passes), grey at 3.6:1 (passes: over the 3:1 floor), an
        # icon at 2.1:1 (passes: over 2:1), a hidden one
        img = Image.new("RGB", (200, 100), (0, 0, 0))
        d = ImageDraw.Draw(img)
        d.rectangle((0, 50, 199, 99), fill=(40, 40, 40))
        d.rectangle((20, 10, 80, 22), fill=(255, 255, 255))     # "text" as a block
        d.rectangle((20, 65, 80, 77), fill=(90, 90, 90))
        d.rectangle((120, 65, 180, 77), fill=(125, 125, 125))
        d.rectangle((100, 0, 199, 49), fill=(40, 40, 40))
        d.rectangle((120, 10, 132, 22), fill=(90, 90, 90))
        draws = os.path.join(tmp, "a.draws")
        with open(draws, "w") as f:
            f.write("theme dark\nscreen 0 0 0 200 100\n")
            f.write("l 0 20 10 61 13 255 255 255 255 1 13 0 Bright\n")
            f.write("l 0 20 65 61 13 90 90 90 255 1 13 0 Dim\n")
            f.write("l 0 120 65 61 13 125 125 125 255 1 13 0 Grey\n")
            f.write("i 0 120 10 13 13 90 90 90 255 3 13 0 \n")
            f.write("l 0 120 30 40 13 255 0 0 255 1 13 0 Hidden\n")
            f.write("l 0 20 65 61 13 90 90 90 255 1 13 1 Greyed\n")
        fl, info, items, screens, px = check_shot(img, draws)
        ok("four measured, the hidden one passed over", info["texts"], 4)
        ok("only the dim one fails", len(fl) == 1 and "'Dim'" in fl[0], True)
        # one start per page: the script up to the page, then each combination
        run = {"name": "t", "script": ["50 SHOT:one", "+10 A", "+4 -", "+16 SHOT:two", "+10 B"]}
        ok("the page's script", page_script(run, "two", ["dark-red", "light-teal"]),
           [(60, "A"), (64, "-"), (80, "SHOT:dark-red"), (80 + STEP - SETTLE, "THEME:light-teal"), (80 + STEP, "SHOT:light-teal")])
        # fixed colours: a panel the same in light and dark
        it = {"kind": "p", "screen": 0, "rect": (0, 0, 100, 50), "color": (30, 26, 52, 255), "state": 3, "size": 0, "text": ""}
        pic = np.zeros((100, 200, 3), dtype=np.uint8)
        pic[:50, :100] = (30, 26, 52)
        by = {c: keyed([dict(it)]) for c in COMBOS}
        scr = {c: {0: (0, 0, 200, 100)} for c in COMBOS}
        pxs = {c: pic for c in COMBOS}
        ok("a panel the same in light and dark is found", any("light and dark" in x for x in check_fixed(by, scr, pxs)), True)
        light = pic.copy()
        light[:50, :100] = (234, 234, 238)
        pxs2 = {c: (light if c.startswith("light") else pic) for c in COMBOS}
        ok("one that follows the theme isn't", any("light and dark" in x for x in check_fixed(by, scr, pxs2)), False)
        t = {"kind": "l", "screen": 0, "rect": (0, 60, 50, 12), "color": (232, 200, 120, 255), "state": 0, "size": 12, "text": "Gold"}
        by3 = {c: keyed([dict(t)]) for c in COMBOS}
        ok("gold text the same in every colour is found", any("seven colours" in x for x in check_fixed(by3, scr, pxs2)), True)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("self-test: %s" % ("all passed" if not fails else "%d failed" % fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
