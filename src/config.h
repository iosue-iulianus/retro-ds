#ifndef RETRODS_CONFIG_H
#define RETRODS_CONFIG_H

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/* Look > Overlay style: RetroDS's own bezel drawn by the app in the
 * player's colours (bezel.c), or the player's PNGs in overlays/ (a screen
 * without one: the bezel in its default colours). OVM_LEGACY: a config from
 * GBA DS before v1.5 (overlays = primary...), settled at start (main.c):
 * custom if overlays/ has PNGs, else generated. (OVM_OFF: only GBA DS's
 * configs; off is overlays = OVL_OFF now.) */
enum { OVM_OFF, OVM_GENERATED, OVM_CUSTOM, OVM_LEGACY };
/* Look > Overlays: off, or on which physical screens (they stay put when the
 * screens are swapped) */
enum { OVL_OFF = 0, OVL_TOP = 1, OVL_BOTTOM = 2, OVL_BOTH = 3 };
/* Display > Shader, in menu order. Each is a fixed pattern multiplied over
 * every GBA pixel (a texture built once, ui.c), so none costs more than the
 * LCD grid; the subpixel presets also brighten the colours to make up for
 * their stripes (the colour table, ui.c). The CRT ones (#229) aren't
 * patterns: real shaders over the game's finished screen (crt.h, in the
 * order of its CRT_*). Ask which with the two below, never with a compare. */
enum { SH_OFF, SH_GRID, SH_SCANLINES, SH_SOFT, SH_SUB_LIGHT, SH_SUB, SH_SUB_STRONG, SH_CRT_GDV_MINI, SH_CRT_PI, SH_CRT_ZFAST, SH_COUNT };
#define SHADER_IS_CRT(sh) ((sh) >= SH_CRT_GDV_MINI && (sh) < SH_COUNT)
#define SHADER_IS_PATTERN(sh) ((sh) > SH_OFF && (sh) < SH_CRT_GDV_MINI)
/* the ones the menus offer: GBA DS's handheld patterns are gone */
#define SHADER_OFFERED(sh) ((sh) == SH_SCANLINES || SHADER_IS_CRT(sh))
extern const char* const shaderNames[SH_COUNT]; /* retrods.cfg's names: off, grid, ... */
/* the fast-forward speeds the pause menu goes through (ff_speed) */
#define FF_SPEED_MIN 2
#define FF_SPEED_MAX 5
/* Hotkeys: the hotkey button held with an action's button does the action
 * (game.c). retrods.cfg: hotkey_<name> = a button (a, b, x, y, l, r, l2, r2,
 * select, start, l3, up, down, left, right) or none. */
enum { HK_QUIT, HK_SAVE, HK_LOAD, HK_BAR, HK_SWAP, HK_SHADER, HK_COUNT };
extern const char* const hotkeyNames[HK_COUNT]; /* quit, save_state, ... */

/* custom_logos (GEN-11): the player's own and scraped logos shrunk to GBA
 * pixels, at full detail (the same size), or not used. */
enum { CL_PIXELATED, CL_FULL, CL_OFF };

#define FACE_BUTTONS 12 /* the buttons Controls maps (faceBtn) */

typedef struct Config {
	char layout[16];   /* auto | span-h | span-v | dual | single */
	bool swap;         /* map on the first (left/top) screen instead of the second */
	bool swapChosen;   /* swap set by the player (a file or the menu); else by the screens' shapes (ui.c) */
	char scale[16];    /* game: 4:3 | integer (Pixel Perfect) */
	char mapScale[16]; /* second screen: integer | fit (both keep its shape) */
	bool smooth;       /* plain linear filtering when scaling (blurry) */
	char borderColor[16]; /* RRGGBB behind the map screen (outside the map image) */
	int overlayMode;   /* OVM_*: overlay_style */
	int overlays;      /* OVL_*: overlays, off or the screens that have them */
	bool bezelLogo;    /* the RetroDS logo in the generated bezel */
	char bezelInner[8], bezelOuter[8]; /* its colours, RRGGBB */
	int shader;        /* SH_*: a pattern over every pixel on both screens, or a CRT shader on the game's (Display > Shader) */
	bool colorCorrection; /* the GBA's screen colours (mGBA's GBA Color shader) */
	bool ghosting;     /* LCD ghosting: each frame of the game shown blended with the one before */
	int lcdStrength;   /* grid, scanline and soft-cell darkness, 0..100 */
	bool vsync;
	bool frameBuffer; /* emulate a frame ahead on a second thread: smoother, a frame more input delay */
	int runAhead;     /* run-ahead (#135): the game's screen shows the picture this many frames on (0: off, 1 or 2: the default) */
	bool pinCores; /* Android: the game thread on a core of its own, the map capture off it (off by default) */
	bool rewind;       /* keep a rewind buffer (hold L2 to rewind) */
	int rewindSeconds; /* how far back */
	int clipSeconds;   /* video clips (Android): Save Clip keeps the last this many seconds (15, 30, 60); 0 off (issue #28) */
	int clipFps;       /* their frames a second: 30 or 60 */
	bool fastForward;  /* hold R2 to fast-forward */
	bool matchDisplay; /* run at the display's refresh rate (if close to the GBA's) instead of 59.73 Hz */
	int mapInterval;   /* frames between periodic map captures (no setting: the capture engine is unused for now) */
	char hotkey[16];   /* home | select | start | l3 (older names: guide = home, back = select) */
	char hotkeyBtn[HK_COUNT][8]; /* each hotkey action's button (hotkey_quit ...), or none */
	int shaderLast;    /* the shader the shader hotkey turns back on (shader_last) */
	char menuCombo[16]; /* select+start | none: buttons held together that open the pause menu */
	int homeButton;    /* raw joystick button number that acts as HOME (-1 = off) */
	bool showFps;
	bool sway;         /* ask sway to fullscreen the window across all outputs */
	int audioLatency;  /* ms */
	bool audioAuto;    /* raise the sound delay a step when the sound keeps running dry (game.c; the setting itself is left alone) */
	bool keepSound;    /* the game and its sound go on while the system holds up a frame's present (game.c keeper) */
	bool perfMax;      /* Linux: CPU, memory and GPU clocks held at their fastest while RetroDS runs (clocks.c); off: the system decides */
	int ffSpeed;       /* fast-forward multiplier (the menu cycles FF_SPEED_MIN..MAX) */
	int screenGapMm;   /* the gap between the two screens' pictures (mm), for what crosses it; -1 the device's known one (else 0) */
	char saveDir[512]; /* battery saves; default: next to the ROM */
	char saveExt[8];   /* their extension: srm (RetroArch's too, so shared), or sav */
	char saveFrom[512]; /* where RetroDS kept them before (<game>.sav), carried over: BananaOS */
	char stateDir[512]; /* save states, thumbnails, prefs; default: <app>/states */
	char stateFolder[12]; /* slots 0-9 and the automatic state: "retrods" (stateDir) or "retroarch" (RetroArch's own, shared: issue #39) */
	char raStateDir[512]; /* RetroArch's state folder when it isn't found from its settings (retroarch_state_dir) */
	char raCfg[512];      /* RetroArch's retroarch.cfg (retroarch_cfg; default: looked for) */
	char romDir[1024]; /* library folders, ':'-separated (Settings > Folders: the Super Nintendo's) */
	char psxDir[1024]; /* the PlayStation games' folder (Settings > Folders); empty: a "psx" folder beside a "snes" one in romDir */
	char dcDir[1024];  /* rom_dir_dc: the Dreamcast games' folder (Settings > Folders, #196); empty: a "dreamcast" folder beside the Super Nintendo's */
	char xboxDir[1024]; /* rom_dir_xbox: the Xbox games' folder (the setup, Settings > Folders; Beta): RetroDS keeps it for RetroDX (#128); empty: none */
	char screenshotDir[512]; /* "Take Screenshot" saves here */
	char cheatDir[1024]; /* RetroArch .cht folders, ':'-separated (searched two levels deep) */
	char patchDir[1024]; /* patches, a folder per game in it (GEN-9); default: <assetDir>/patches */
	char libraryView[8]; /* game list: "list" (names) or "grid" (logos) */
	/* SteamGridDB (issue #37): the game list's art from steamgriddb.com, with
	 * the player's own API key (sgdb.c); off by default */
	bool sgdbOn;          /* steamgriddb */
	bool launchbox;       /* launchbox: each game's printed disc or cartridge label, fetched once (gamepic.h, #267) */
	char pauseMenu[12];   /* pause_menu: the Game page as "compact" (the slot's picture on a card, the rest as lists) or "gallery" (the slots as a strip of pictures) */
	char sgdbLayout[8];   /* steamgriddb_layout: fill (the hero covers the top screen) | banner (all of it across the top) */
	char sgdbLogo[16];    /* steamgriddb_logo: where the game's logo goes over it: left | bottomcentre | bottomright | centre | topleft | topcentre | right (bottom left, top right) */
	int sgdbLogoSize;     /* steamgriddb_logo_size: its size, percent of the usual (70 to 150) */
	bool sgdbBounce;      /* steamgriddb_bounce: the logo bobs gently on the top screen */
	bool sgdbTiles;       /* steamgriddb_tiles: the grid's tiles are the hero with the logo over it */
	char sgdbBrand[8];    /* steamgriddb_brand: RetroDS's own logo over it (always at the top left): on | off */
	int sgdbBrandSize;    /* steamgriddb_brand_size: its size, percent of the one without SteamGridDB: 100, 80 or 65 (0, from before: off) */
	bool sgdbSave;        /* steamgriddb_save: the picture of where the game carries on from over it, bottom right */
	char sgdbKey[80];     /* steamgriddb_key: the API key, instead of the one entered in Settings (never written by RetroDS) */
	char esConfigDir[512]; /* EmulationStation's config folder (Settings: RetroDS in EmulationStation) */
	char assetDir[512]; /* art/ and cache/ (folders.h), logos/ etc.; default: the data folder */
	char logoFolder[512]; /* scraped logos, found by the ROM's file name (GEN-11); empty: none */
	int customLogos;      /* the player's own and scraped logos (GEN-11): CL_PIXELATED, CL_FULL or CL_OFF */
	char dataDir[512]; /* data_dir: RetroDS's data folder (states/, cheats/...); default: the app's folder (paths.c data_dir_setup) */
	char touchScreen[16]; /* first | second: which screen has the touch panel */
	char topScreen[16];   /* Android: auto | app | second: which display is the top screen */
	char screenPpi[32];   /* "top,bottom": the screens' pixels per inch, instead of what the system says */
	char touchMap[16];    /* window | screen: how touch coordinates map */
	/* Read the touchscreen straight from this input device (/dev/input/eventN)
	 * instead of SDL's touches (the RG DS Plus's Stock Linux OS: weston hands
	 * RetroDS none); its coordinates are fractions of the touch screen.
	 * touch_rotate: 0, 90, 180 or 270 degrees; -1: by the panel's shape. */
	char touchDevice[128];
	int touchRotate;
	bool autoSave;        /* save a resume point on quitting the game (save_on_quit) */
	bool autoLoad;        /* load it on launching the game (auto_load) */
	bool barPinned;       /* the quick bar stays up (quick_bar_pinned) */
	bool barHint;         /* "Tap the screen to open the menu" at a game's start (quick_bar_hint) */
	bool haptics;         /* haptics (#109): a tick as the selection moves through the menus (haptics.h) */
	bool replayStart;     /* replay_start: the state loaded at the start is a bug report's rewound one (tools/replay.py) */
	bool testRun;         /* a scripted run in folders of its own (test_run; scripts/duo-run.sh): the save beside the ROM isn't carried over */
	bool nameTags;        /* library keeps (USA), (En,Fr) etc. in game names */
	bool showAll;         /* library lists games without a map profile too */
	char openOn[12];      /* open_on (#269): consoles | games: what RetroDS opens on */
	char accent[16];      /* the menus' colour: auto (each console's own, consoles.h) | red | purple | blue | teal | green | orange | pink (accent) */
	bool lightTheme;      /* the light theme for the menus' buttons (theme = light) */
	char startAnim[8];    /* game_start_animation (#95): console | disc | wipe | random | none (Off): what plays when a game starts or closes */
	bool startAnimTest;   /* game_start_animation_test: the animation in a scripted run too (look, duo-run; off otherwise) */
	bool easterEggs;      /* easter_eggs (#268): once in a while a Super Nintendo game wants its cartridge blown on (blow.h) */
	bool setupDone;       /* setup_done: the setup (#81) was finished or skipped, or RetroDS was here before it (prefs.cfg) */
	bool setupShow;       /* setup_show: the setup opens with the game list anyway (the tests; not kept) */
	int setupStep;        /* setup_step: the step it opens at, with setup_show (the tests' pictures of each) */
	bool retrodxDebugTest; /* retrodx_debug_test: NFL 2K5 goes to RetroDX's debug build (io.github.iosue_iulianus.retrodx.debug), never installed by RetroDS: the tests on the owner's Duo leave the installed RetroDX alone (#128) */
	bool setupFirstStartTest; /* setup_first_start_test: the first-start rule in a scripted run too (the tests, a Duo run; off otherwise) */
	bool setupFilesTest;  /* setup_files_test: the setup's Your files shown as if All files access weren't allowed (the tests, a Duo run) */
	char raBannerStyle[8];  /* ra_banner_style (#84): card | pill | corner: how RetroAchievements' notices look */
	char raBannerPos[16];   /* ra_banner_position (#84): top_left | top_center | top_right | bottom_left | bottom_center | bottom_right */
	char raPage[8];         /* ra_page (#84): list | grid: the achievements page in the pause menu */
	char raSoundCommon[8];  /* ra_unlock_sound_common: off | green | blue: an unlock's sound (the owner's two sets, Dec 12, 2026) */
	char raSoundRare[8];    /* ra_unlock_sound_rare: off | green | blue: a rare one's (under 10% of players have it) */
	/* Super Mario World's second screen (SMW-20): only that game shows these rows */
	char smwBackdrop[8];  /* game, sea, pattern, black */
	char smwPanels[8];    /* black, cream */
	bool smwRunMeter;
	bool smwHideStatus;   /* SMW-21: the game screen's status bar left out (the bsnes patch) */
	bool dkcHideCounters; /* DKC-7: Donkey Kong Country's own counters left out of its screen (the bsnes patch) */
	bool dkc2HideCounters; /* DKC2-7: the same for Donkey Kong Country 2 */
	char dkc3Backdrop[12]; /* DKC3-16: tv, mountains, select, world */
	bool dkc3HideCounters; /* DKC3-8: and for Donkey Kong Country 3 */
	/* Yoshi's Island's second screen (YI-9) */
	char yiBackground[8]; /* chalk, black */
	char recvBackdrop[8]; /* CV-12: black, grid */
	bool ff6PartyList;    /* FF6-2: the party's list over the game screen's battle windows (off: the game screen is never covered) */
	int dcAniso;          /* Flycast's anisotropic filtering: 0 (off), 2, 4, 8 or 16 */
	bool dcVga;           /* the game is told a VGA box is plugged in (else a television) */
	int dcRegion;         /* the console's region: 0 USA, 1 Japan, 2 Europe */
	bool dcWide;          /* Flycast's widescreen hack */
	int dcVmuSize;        /* the VMU on the second screen: 1 or 2 times the real one's size, 0 the largest that fits */
	bool dcPad;           /* the pad's window drawn round the VMU (an exception to Philosophy 3: the owner, Dec 19, 2026) */
	int dcResolution;     /* a Dreamcast game's picture, drawn by Flycast at this many lines: 480 (the console's own), 720, 960, 1080 or 1440 */
	bool yiCrying;        /* YI-18: Baby Mario's crying (off: the game's code skips it, as a Game Genie would) */
	bool dcBottom;        /* a Dreamcast game on the bottom screen (its own setting: the top unless the player says, whatever the other games' is) */
	bool drillShaft;      /* DRILL-9: Mr. Driller's shaft on the upper screen */
	int drillGapMm;       /* DRILL-3: its own gap between the screens (mm); -1 the device's known one */
	bool drillBottom;     /* DRILL-7: Mr. Driller on the bottom screen (its own setting: there unless the player says) */
	bool yiBeeps;         /* YI-18: the countdown's beeps */
	bool leftStickDpad;   /* the left stick also presses the D-pad in games (left_stick_dpad, issue #57) */
	int turboRate;        /* Turbo A / Turbo B: presses a second, 10, 15 or 20 (turbo_rate, issue #55) */
	char faceBtn[FACE_BUTTONS][12]; /* what each button gives the game (button_right, _bottom, _top, _left, _l, _r, _dpad_up, _dpad_down, _dpad_left, _dpad_right, _l2, _r2: a, b, x, y, l, r, l2, r2, up, down, left, right, start, select, turbo_a, turbo_b, none); empty: the pad's own */
	/* RetroAchievements (casual mode): auto = on when an account is signed
	 * in (the game list's Settings, or ra_username below), 1, 0 */
	char raMode[8];
	char raUser[128], raPassword[256]; /* instead of the Settings' sign-in */
	/* the file ra_password / steamgriddb_key came from, empty if none or the
	 * command line: RetroDS moves them out of it into its own storage (#90:
	 * the password once signed in, as a token; the key as it is) */
	char raPasswordFrom[1100], sgdbKeyFrom[1100];
	char raHost[256];     /* testing: another server */
	bool updateCheck;     /* look for a new release once a day (the game list's Settings can switch it) */
	char updateUrl[256];  /* testing: the release API to ask instead of GitHub's */
	char rom[512];        /* launch straight into this game (skips the library) */
	char language[16];    /* the interface's language (i18n.h): auto (the system's), en or a catalogue's code */

	/* testing / automation */
	char loadState[512];
	int quitAfter;     /* UI ticks */
	char inputScript[512];
} Config;

void config_defaults(Config* c);

/* ---- the settings the menus offer (docs/MENUS.md): the game list's Settings
 * (for all games) and, later, the pause menu (this game or all) show the same
 * rows, from this table. A setting is a bool, an int or a string in Config
 * with a list of choices (each with the text retrods.cfg uses), or a number
 * in a range; fast forward is two keys in one row. */
enum { SF_BOOL, SF_INT, SF_STR, SF_FF, SF_DIR }; /* (SF_DIR: a folder, chosen in Android's picker, kept in library.cfg: #81) */
typedef struct {
	const char* value; /* as retrods.cfg writes it */
	const char* label; /* as the menu says it */
	int ival;          /* SF_BOOL / SF_INT: the field's value for it */
} SettingChoice;
typedef struct {
	const char* key;
	const char* label;
	int field;
	size_t off, size; /* the field in Config */
	const SettingChoice* choices;
	int nChoices;     /* 0: a number from min to max in steps */
	int min, max, step;
	const char* unit; /* after a number: "%" or " s" */
	const char* note; /* one line, for the selected row */
} Setting;
const Setting* config_setting(const char* key);
/* The note for the selected row: the setting's own, Run-ahead's on a device it's off by default on, or what the chosen CRT shader needs */
const char* config_setting_note(const Config* c, const Setting* s);
/* Run-ahead is on by default here (2 frames): the Retroid Pocket Duo and the AYN Thor (#188) */
bool config_runs_ahead_here(void);
int config_setting_count(void);
const Setting* config_setting_at(int i);
/* copy the setting's field(s) from src to dst (fast forward: both of its fields) */
void config_setting_copy(Config* dst, const Config* src, const Setting* s);
/* the choice the setting is at, or -1 (a number off the list, or none) */
int config_setting_index(const Config* c, const Setting* s);
/* the value as the row shows it ("Pixel Perfect", "On", "30 s") */
void config_setting_text(const Config* c, const Setting* s, char* out, size_t n);
/* step by dir (+1 / -1), round at the ends; false if nothing changed */
bool config_setting_step(Config* c, const Setting* s, int dir);
/* the lines retrods.cfg would hold for the setting's value: [n][2] key, value; returns n */
int config_setting_lines(const Config* c, const Setting* s, char lines[2][2][24]);
/* Updates (or adds) key = value lines in a file of the app's own (prefs.cfg), keeping
 * every other line. */
void config_kv_update(const char* path, const char* header, int n, const char* const kv[][2]);
/* Takes the lines for these keys out of the file (it's removed when nothing but a comment is left) */
void config_kv_remove(const char* path, int n, const char* const keys[]);
/* The keys a file holds, up to max of size 40: returns how many */
int config_kv_keys(const char* path, int max, char keys[][40]);
/* One key = value, as retrods.cfg has it (false: not a key) */
bool config_set_option(Config* c, const char* key, const char* val);
/* Loads key=value lines; missing file is not an error. */
void config_load_file(Config* c, const char* path);
/* A game's own settings (issue #53): the lines of its file (states/<game>.cfg)
 * that are for one game only (config_key_per_game), put over the settings
 * as they are, except what was given on the command line. Returns how many
 * lines were used. */
int config_load_game_file(Config* c, const char* path);
bool config_key_per_game(const char* key);
/* Parses --key=value / --flag arguments and an optional ROM path. Returns false on error. */
bool config_parse_args(Config* c, int argc, char** argv);
void config_usage(const char* argv0);

/* RetroDS's own logo is shown over the art (steamgriddb_brand On, and a size) */
static inline bool config_brand_on(const Config* c) {
	return strcmp(c->sgdbBrand, "off") && c->sgdbBrandSize > 0;
}

#endif
