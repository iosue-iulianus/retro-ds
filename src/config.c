#include "config.h"
#include "i18n.h"
#include "i18n_data.h"
#include "retrodx.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <strings.h>

const char* const shaderNames[SH_COUNT] = { N_("off"), "grid", "scanlines", "soft", "subpixels-light", "subpixels", "subpixels-strong", "crt-gdv-mini", "crt-pi", "zfast-crt" };
const char* const hotkeyNames[HK_COUNT] = { "quit", "save_state", "load_state", "quick_menu", "swap_screens", "shader" };
static const char* const hotkeyDefaults[HK_COUNT] = { "start", "r", "l", "x", "y", "b" };

void config_defaults(Config* c) {
	memset(c, 0, sizeof(*c));
	strcpy(c->layout, "auto");
	strcpy(c->saveExt, "srm"); /* (the SNES convention, RetroArch's too: the same file for both) */
	strcpy(c->stateFolder, "retrods");
	strcpy(c->scale, "4:3");
	strcpy(c->mapScale, "fit"); /* (the owner, Dec 7, 2026) */
	strcpy(c->openOn, "consoles"); /* (the owner, Dec 28, 2026, #269) */
	strcpy(c->accent, "auto"); /* (the owner, Dec 27, 2026, #194; red until then. A color stepped to in a menu is in prefs.cfg, red too: that's kept) */
	strcpy(c->startAnim, "random"); /* (the owner, Dec 28, 2026: "so either will play"; Console until then) */
	strcpy(c->raBannerStyle, "corner"); /* (the owner's defaults, Dec 12, 2026, #84) */
	strcpy(c->raBannerPos, "top_right");
	strcpy(c->raPage, "list");
	strcpy(c->raSoundCommon, "green"); /* (the owner, Dec 12, 2026) */
	strcpy(c->raSoundRare, "green");
	strcpy(c->hotkey, "home");
	for (int i = 0; i < HK_COUNT; ++i) strcpy(c->hotkeyBtn[i], hotkeyDefaults[i]);
	c->shaderLast = SH_SCANLINES;
	strcpy(c->menuCombo, "none");
	strcpy(c->romDir, "/storage/roms/snes");
	strcpy(c->screenshotDir, "/storage/roms/screenshots");
	strcpy(c->cheatDir, "/config/retroarch/cheats:/storage/.config/retroarch/cheats");
	strcpy(c->esConfigDir, "/storage/.config/emulationstation");
	strcpy(c->libraryView, "grid"); /* (the logos: the owner, Dec 7, 2026) */
	strcpy(c->pauseMenu, "compact");
	strcpy(c->sgdbLayout, "fill");
	strcpy(c->sgdbLogo, "left");
	strcpy(c->sgdbBrand, "on");
	c->sgdbSave = true;
	c->launchbox = true; /* (the owner, Dec 27, 2026) */
	c->sgdbLogoSize = 100;
	c->sgdbBounce = true;
	c->sgdbBrandSize = 100;
	c->sgdbTiles = true;
	strcpy(c->touchScreen, "second");
	strcpy(c->topScreen, "auto");
	strcpy(c->touchMap, "window");
	c->touchRotate = -1;
	c->customLogos = CL_FULL; /* (no setting since Nov 25, 2026: the player's own and scraped logos, at full detail) */
	c->rewind = true;
	c->rewindSeconds = 30;
	/* (on, at its most, on the Duo and the Thor: the owner, Dec 17, 2026. A game the device can't hold
	 * it in lowers it by itself, game.c, but only for speed: on the Duo Lite's older chip it ran flat
	 * out, slow and hot. Off on every other device: the owner, Dec 20, 2026, #188) */
	c->runAhead = config_runs_ahead_here() ? 2 : 0;
	c->clipSeconds = 0; /* (off by default: the owner, Dec 3, 2026) */
	c->clipFps = 30;
	c->overlayMode = OVM_GENERATED;
	c->overlays = OVL_OFF; /* (no bezel: on OLED screens the black round the picture is the frame) */
	c->bezelLogo = true;
	snprintf(c->smwBackdrop, sizeof c->smwBackdrop, "pattern");
	snprintf(c->smwPanels, sizeof c->smwPanels, "black");
	c->smwRunMeter = true;
	c->smwHideStatus = true; /* (SMW-21: hidden by default, the owner, Dec 3, 2026) */
	c->dkcHideCounters = true; /* (DKC-7: hidden by default, the owner, Dec 23, 2026) */
	c->dkc2HideCounters = true; /* (DKC2-7: the same, Dec 24, 2026) */
	snprintf(c->dkc3Backdrop, sizeof c->dkc3Backdrop, "tv"); /* (DKC3-16) */
	c->dkc3HideCounters = true; /* (DKC3-8: the same, Dec 26, 2026) */
	snprintf(c->yiBackground, sizeof c->yiBackground, "chalk"); /* (YI-9: the owner, Dec 6, 2026) */
	snprintf(c->recvBackdrop, sizeof c->recvBackdrop, "black"); /* (CV-12: the owner, Dec 31, 2026) */
	c->drillShaft = c->drillBottom = true; /* (DRILL-9, DRILL-7: the owner, Dec 31, 2026) */
	c->drillGapMm = 0; /* (DRILL-3: straight on, the owner, Jan 2, 2027, after playing both) */
	c->dcAniso = 4; /* (Flycast's own) */
	c->dcVmuSize = 1; /* (the real VMU's size: the owner, Dec 19, 2026) */
	c->dcPad = true;
	c->dcResolution = 480; /* (the console's own picture till the player says) */
	c->yiCrying = c->yiBeeps = true; /* (YI-18: the game as it is till the player says) */
	c->ff6PartyList = true; /* (FF6-2: on, till the player says) */
	strcpy(c->bezelInner, "1A1A1A");
	strcpy(c->bezelOuter, "102060");
	c->mapInterval = 60;
	c->sway = true;
	c->matchDisplay = true; /* (the game at the display's rate, as RetroArch's default: the owner, Dec 13, 2026, #75) */
	c->audioLatency = 64;
	c->audioAuto = true;
	c->keepSound = true;
	c->ffSpeed = 3;
	c->screenGapMm = -1;
	c->fastForward = true;
	c->pinCores = false; /* tried on the RG DS Plus: no better (docs/ANDROID.md) */
	c->autoSave = true;
	c->autoLoad = true;
	c->barHint = true;
	c->haptics = true;
	c->easterEggs = true;
	c->updateCheck = true;
	c->showAll = false;
	c->nameTags = false;
	strcpy(c->raMode, "auto");
	c->homeButton = -1;
	c->leftStickDpad = true;
	c->turboRate = 15;
	c->lcdStrength = 35;
	strcpy(c->borderColor, "000000");
	strcpy(c->language, "auto");
}

bool config_runs_ahead_here(void) {
	const RetrodxDevice* d = retrodx_this_device_runs_ahead();
	static int said; /* (once a run: for a test's log) */
	if (!said && (said = 1)) {
		/* (as Android names the device: a bug report from one RetroDS doesn't know yet says what to add, #187) */
		char maker[96] = "", model[96] = "", soc[64] = "";
		retrodx_this_device_names(maker, model, soc);
		fprintf(stderr, "device: maker \"%s\", model \"%s\", chip \"%s\"\n", maker, model, soc);
		fprintf(stderr, "device: run-ahead on by default: %s\n", d ? d->name : "no (not the Retroid Pocket Duo, or an AYN Thor known to have the Snapdragon 8 Gen 2)");
	}
	return d != NULL;
}

const char* config_setting_note(const Config* c, const Setting* s) {
	if (!strcmp(s->key, "run_ahead") && !config_runs_ahead_here()) {
		static int said; /* (once a run: for a test's log) */
		if (!said && (said = 1)) fprintf(stderr, "settings: Run-ahead's note says it's off by default on this device\n");
		return N_("Less input delay, more work for the device. Off by default on this device: it can be too heavy for its chip. Try 1 frame first.");
	}
	/* (the owner, Dec 24, 2026: said wherever one is chosen, whatever the
	 * device; only the Retroid Pocket Duo has run them) */
	if (!strcmp(s->key, "shader") && SHADER_IS_CRT(c->shader)) {
		static int said;
		if (!said && (said = 1)) fprintf(stderr, "settings: Shader's note says what the CRT shaders need\n");
		return N_("CRT shaders work best in medium performance mode or higher. Not tested on the Duo Lite or Pocket DS: use Basic scanlines there.");
	}
	return s->note;
}

static bool parse_bool(const char* v) {
	return !strcmp(v, "1") || !strcasecmp(v, "true") || !strcasecmp(v, "yes") || !strcasecmp(v, "on");
}

static bool set_option(Config* c, const char* key, const char* val) {
#define STR(name, field) \
	if (!strcmp(key, name)) { \
		snprintf(c->field, sizeof(c->field), "%s", val); \
		return true; \
	}
#define BOOL(name, field) \
	if (!strcmp(key, name)) { \
		c->field = parse_bool(val); \
		return true; \
	}
#define INT(name, field) \
	if (!strcmp(key, name)) { \
		c->field = atoi(val); \
		return true; \
	}
	STR("layout", layout)
	STR("smw_backdrop", smwBackdrop)
	STR("smw_panels", smwPanels)
	BOOL("smw_run_meter", smwRunMeter)
	BOOL("smw_hide_status", smwHideStatus)
	BOOL("dkc_hide_counters", dkcHideCounters)
	BOOL("dkc2_hide_counters", dkc2HideCounters)
	STR("dkc3_backdrop", dkc3Backdrop)
	BOOL("dkc3_hide_counters", dkc3HideCounters)
	STR("yi_background", yiBackground)
	STR("recv_backdrop", recvBackdrop)
	INT("dc_resolution", dcResolution)
	INT("dc_anisotropic", dcAniso)
	BOOL("dc_vga", dcVga)
	INT("dc_region", dcRegion)
	BOOL("dc_widescreen", dcWide)
	INT("dc_vmu_size", dcVmuSize)
	BOOL("dc_controller", dcPad)
	BOOL("dc_game_screen", dcBottom)
	BOOL("drill_shaft", drillShaft)
	BOOL("drill_game_screen", drillBottom)
	BOOL("yi_crying", yiCrying)
	BOOL("yi_beeps", yiBeeps)
	BOOL("ff6_party_list", ff6PartyList)
	if (!strcmp(key, "swap")) {
		c->swap = parse_bool(val);
		c->swapChosen = true;
		return true;
	}
	if (!strcmp(key, "scale")) {
		/* 4:3 (as on a TV) or integer (Pixel Perfect). GBA DS's fit, zoom and
		 * stretch all meant filling the screen: 4:3 now */
		snprintf(c->scale, sizeof(c->scale), "%s", !strcmp(val, "integer") ? "integer" : "4:3");
		return true;
	}
	if (!strcmp(key, "map_scale")) {
		/* (the second screen keeps its picture's shape: zoom and stretch,
		 * which didn't, are fit now) */
		snprintf(c->mapScale, sizeof(c->mapScale), "%s", !strcmp(val, "integer") ? "integer" : "fit");
		return true;
	}
	/* (GBA DS's smooth scaling, colour correction and LCD ghosting are gone:
	 * an old file's values are read and ignored) */
	if (!strcmp(key, "smooth") || !strcmp(key, "color_correction") || !strcmp(key, "lcd_ghosting")) return true;
	if (!strcmp(key, "shader")) {
		for (int i = 0; i < SH_COUNT; ++i) {
			if (!strcasecmp(val, shaderNames[i])) c->shader = i;
		}
		if (!SHADER_OFFERED(c->shader)) c->shader = SH_OFF; /* (GBA DS's handheld patterns are gone) */
		return true;
	}
	if (!strcmp(key, "lcd_grid")) {
		/* (before v1.4.12: the grid on or off) */
		(void) val; /* (the grid is gone) */
		return true;
	}
	if (!strcmp(key, "overlays")) {
		/* off / both / top / bottom. Before (SNES DS, GBA DS): generated /
		 * custom, the style, meaning on (overlay_screens said where); from
		 * GBA DS before v1.5 primary / secondary / 1, the player's PNGs:
		 * OVM_LEGACY */
		if (!strcmp(val, "off") || !strcmp(val, "none") || !strcmp(val, "0") || !strcasecmp(val, "false")) c->overlays = OVL_OFF;
		else if (!strcmp(val, "both")) c->overlays = OVL_BOTH;
		else if (!strcmp(val, "top")) c->overlays = OVL_TOP;
		else if (!strcmp(val, "bottom")) c->overlays = OVL_BOTTOM;
		else if (!strcmp(val, "generated") || !strcmp(val, "custom")) {
			c->overlayMode = !strcmp(val, "custom") ? OVM_CUSTOM : OVM_GENERATED;
			c->overlays = OVL_BOTH;
		} else {
			c->overlayMode = OVM_LEGACY;
			c->overlays = !strcmp(val, "primary") ? OVL_TOP : !strcmp(val, "secondary") ? OVL_BOTTOM : OVL_BOTH;
		}
		return true;
	}
	if (!strcmp(key, "overlay_screens")) { /* (before: where, when overlays said on) */
		if (c->overlays != OVL_OFF) c->overlays = !strcmp(val, "top") ? OVL_TOP : !strcmp(val, "bottom") ? OVL_BOTTOM : OVL_BOTH;
		return true;
	}
	if (!strcmp(key, "overlay_style")) {
		c->overlayMode = !strcmp(val, "custom") ? OVM_CUSTOM : OVM_GENERATED;
		return true;
	}
	BOOL("bezel_logo", bezelLogo)
	if (!strcmp(key, "bezel_inner") || !strcmp(key, "bezel_outer")) {
		/* RRGGBB (a # in front is fine); anything else keeps the default */
		const char* h = val[0] == '#' ? val + 1 : val;
		bool ok = strlen(h) == 6;
		for (int i = 0; ok && i < 6; ++i) ok = isxdigit((unsigned char) h[i]);
		if (ok) {
			char* f = key[6] == 'i' ? c->bezelInner : c->bezelOuter;
			for (int i = 0; i < 6; ++i) f[i] = (char) toupper((unsigned char) h[i]);
			f[6] = 0;
		}
		return true;
	}
	STR("border_color", borderColor)
	STR("language", language)
	INT("lcd_strength", lcdStrength)
	BOOL("vsync", vsync)
	BOOL("pin_cores", pinCores)
	BOOL("frame_buffer", frameBuffer)
	INT("run_ahead", runAhead)
	STR("logo_folder", logoFolder)
	if (!strcmp(key, "custom_logos") || !strcmp(key, "logo_pixelate")) return true; /* (gone: read and ignored) */
	BOOL("match_display", matchDisplay)
	BOOL("rewind", rewind)
	BOOL("keep_sound", keepSound)
	BOOL("audio_auto", audioAuto)
	INT("rewind_seconds", rewindSeconds)
	INT("clip_seconds", clipSeconds)
	INT("clip_fps", clipFps)
	if (!strcmp(key, "screen_gap_mm") || !strcmp(key, "drill_gap_mm")) {
		/* (Automatic is saved as the word, as the menu's choice is named: read as a number it was 0, None, from the next start on) */
		*(key[0] == 's' ? &c->screenGapMm : &c->drillGapMm) = !strcmp(val, "auto") ? -1 : atoi(val);
		return true;
	}
	if (!strcmp(key, "ab_swap")) return true; /* (gone: the handheld sets its own layout) */
	STR("hotkey", hotkey)
	if (!strcmp(key, "hotkey_fps")) return true; /* (a test build's: the quick menu has the FPS counter) */
	if (!strncmp(key, "hotkey_", 7)) {
		for (int i = 0; i < HK_COUNT; ++i) {
			if (strcmp(key + 7, hotkeyNames[i])) continue;
			snprintf(c->hotkeyBtn[i], sizeof(c->hotkeyBtn[i]), "%s", val);
			for (char* p = c->hotkeyBtn[i]; *p; ++p) *p = (char) tolower((unsigned char) *p);
			return true;
		}
	}
	if (!strcmp(key, "shader_last")) {
		for (int i = 1; i < SH_COUNT; ++i) {
			if (!strcasecmp(val, shaderNames[i])) c->shaderLast = i;
		}
		if (!SHADER_OFFERED(c->shaderLast)) c->shaderLast = SH_SCANLINES;
		return true;
	}
	STR("menu_combo", menuCombo)
	INT("home_button", homeButton)
	BOOL("show_fps", showFps)
	BOOL("sway", sway)
	INT("audio_latency", audioLatency)
	INT("ff_speed", ffSpeed)
	BOOL("fast_forward", fastForward)
	STR("save_dir", saveDir)
	STR("save_ext", saveExt)
	STR("save_from", saveFrom)
	STR("state_dir", stateDir)
	STR("state_folder", stateFolder)
	STR("retroarch_state_dir", raStateDir)
	STR("retroarch_cfg", raCfg)
	STR("rom_dir", romDir)
	STR("rom_dir_psx", psxDir)
	STR("rom_dir_dc", dcDir)
	STR("rom_dir_xbox", xboxDir)
	STR("cheat_dir", cheatDir)
	STR("patch_dir", patchDir)
	STR("screenshot_dir", screenshotDir)
	STR("asset_dir", assetDir)
	STR("data_dir", dataDir)
	if (!strcmp(key, "performance")) {
		c->perfMax = !strcmp(val, "max");
		return true;
	}
	if (!strcmp(key, "pause_services")) return true; /* (read by launch.sh on ROCKNIX: services in the way stopped for the run) */
	if (!strcmp(key, "watch_system")) return true; /* (read by launch.sh on ROCKNIX: kernel, journal and sway events in the log) */
	if (!strcmp(key, "cpu_performance")) return true; /* (v1.5.3, launch.sh's: always on unless 0; now performance, off by default) */
	if (!strcmp(key, "data_dir_now")) return true; /* (data-folder.cfg: where the data is, written by the app) */
	STR("touch_screen", touchScreen)
	STR("top_screen", topScreen)
	STR("screen_ppi", screenPpi)
	STR("touch_map", touchMap)
	STR("touch_device", touchDevice)
	INT("touch_rotate", touchRotate)
	if (!strcmp(key, "auto_resume")) {
		/* older configs: both at once */
		c->autoSave = c->autoLoad = parse_bool(val);
		return true;
	}
	BOOL("save_on_quit", autoSave)
	BOOL("auto_load", autoLoad)
	BOOL("quick_bar_pinned", barPinned)
	BOOL("quick_bar_hint", barHint)
	BOOL("haptics", haptics)
	BOOL("easter_eggs", easterEggs)
	BOOL("test_run", testRun)
	BOOL("replay_start", replayStart)
	BOOL("show_all", showAll)
	BOOL("left_stick_dpad", leftStickDpad)
	STR("open_on", openOn)
	STR("accent", accent)
	if (!strcmp(key, "game_start_animation")) {
		/* (Off is "none" since #273; "off" on the command line too) */
		snprintf(c->startAnim, sizeof(c->startAnim), "%s", !strcmp(val, "off") ? "none" : val);
		return true;
	}
	BOOL("game_start_animation_test", startAnimTest)
	BOOL("setup_done", setupDone)
	BOOL("setup_show", setupShow)
	INT("setup_step", setupStep)
	BOOL("retrodx_debug_test", retrodxDebugTest)
	BOOL("setup_first_start_test", setupFirstStartTest)
	BOOL("setup_files_test", setupFilesTest)
	STR("ra_banner_style", raBannerStyle)
	STR("ra_banner_position", raBannerPos)
	STR("ra_page", raPage)
	STR("ra_unlock_sound_common", raSoundCommon)
	STR("ra_unlock_sound_rare", raSoundRare)
	if (!strcmp(key, "theme")) {
		c->lightTheme = !strcmp(val, "light") || parse_bool(val);
		return true;
	}
	INT("turbo_rate", turboRate)
	if (!strncmp(key, "button_", 7)) {
		static const char* const faces[FACE_BUTTONS] = { "right", "bottom", "top", "left", "l", "r", "dpad_up", "dpad_down", "dpad_left", "dpad_right", "l2", "r2" };
		for (int i = 0; i < FACE_BUTTONS; ++i) {
			if (strcmp(key + 7, faces[i])) continue;
			snprintf(c->faceBtn[i], sizeof(c->faceBtn[i]), "%s", val);
			for (char* q = c->faceBtn[i]; *q; ++q) *q = (char) tolower((unsigned char) *q);
			return true;
		}
	}
	BOOL("name_tags", nameTags)
	STR("retroachievements", raMode)
	STR("ra_username", raUser)
	STR("ra_password", raPassword)
	STR("ra_host", raHost)
	BOOL("update_check", updateCheck)
	STR("update_url", updateUrl)
	STR("load_state", loadState)
	INT("quit_after", quitAfter)
	STR("es_config_dir", esConfigDir)
	STR("library_view", libraryView)
	BOOL("steamgriddb", sgdbOn)
	BOOL("launchbox", launchbox)
	STR("pause_menu", pauseMenu)
	STR("steamgriddb_layout", sgdbLayout)
	STR("steamgriddb_logo", sgdbLogo)
	if (!strcmp(key, "steamgriddb_brand")) {
		/* (On or Off since Dec 11, 2026, always at the top left: the owner;
		 * before, its place, Top left or Top right: either is On) */
		snprintf(c->sgdbBrand, sizeof(c->sgdbBrand), "%s", !strcmp(val, "off") ? "off" : "on");
		return true;
	}
	BOOL("steamgriddb_save", sgdbSave)
	INT("steamgriddb_logo_size", sgdbLogoSize)
	BOOL("steamgriddb_bounce", sgdbBounce)
	INT("steamgriddb_brand_size", sgdbBrandSize)
	BOOL("steamgriddb_tiles", sgdbTiles)
	STR("steamgriddb_key", sgdbKey)
	STR("input_script", inputScript)
	return false;
#undef STR
#undef BOOL
#undef INT
}

/* the keys given on the command line: they win over a game's own file too */
static char cliKeys[48][64];
static int nCliKeys;

/* Settings a game's own file (states/<game>.cfg, issue #53) may hold: the
 * ones that are read when a game starts or while it plays. Everything else
 * (folders, accounts, updates, how the screens are found, hotkeys, the
 * touch panel) is for all games. */
static const char* const perGameKeys[] = {
	"swap", "scale", "map_scale", "border_color", "overlays", "overlay_style", "bezel_logo", "bezel_inner",
	"bezel_outer", "shader", "lcd_strength", "frame_buffer", "run_ahead", "match_display",
	"rewind", "rewind_seconds",
	"fast_forward", "ff_speed", "show_fps", "audio_latency", "screen_gap_mm",
	"save_on_quit", "auto_load", "left_stick_dpad", "turbo_rate", "button_right", "button_bottom", "button_top", "button_left",
	"button_l", "button_r", "button_l2", "button_r2", "button_dpad_up", "button_dpad_down", "button_dpad_left", "button_dpad_right",
	"smw_backdrop", "smw_panels", "smw_run_meter", "smw_hide_status", "dkc_hide_counters", "dkc2_hide_counters", "dkc3_backdrop", "dkc3_hide_counters", "yi_background", "yi_crying", "yi_beeps", "recv_backdrop", "dc_resolution", "dc_anisotropic", "dc_vga", "dc_region", "dc_widescreen", "dc_vmu_size", "dc_controller", "dc_game_screen", "drill_shaft", "drill_game_screen", "drill_gap_mm",
	"ff6_party_list",
	"clip_seconds", "clip_fps", /* (#66: the owner, Dec 10, 2026: each game its own) */
};

bool config_key_per_game(const char* key) {
	for (size_t i = 0; i < sizeof(perGameKeys) / sizeof(perGameKeys[0]); ++i)
		if (!strcmp(key, perGameKeys[i])) return true;
	return false;
}

static bool cli_has(const char* key) {
	for (int i = 0; i < nCliKeys; ++i)
		if (!strcmp(cliKeys[i], key)) return true;
	return false;
}

static int load_file(Config* c, const char* path, bool game) {
	int applied = 0;
	FILE* f = fopen(path, "r");
	if (!f) {
		return 0;
	}
	char line[1024];
	while (fgets(line, sizeof(line), f)) {
		char* p = line;
		while (isspace((unsigned char) *p)) ++p;
		if (!*p || *p == '#' || *p == ';') continue;
		char* eq = strchr(p, '=');
		if (!eq) continue;
		*eq = 0;
		char* key = p;
		char* val = eq + 1;
		char* end = eq - 1;
		while (end >= key && isspace((unsigned char) *end)) *end-- = 0;
		while (isspace((unsigned char) *val)) ++val;
		end = val + strlen(val) - 1;
		while (end >= val && isspace((unsigned char) *end)) *end-- = 0;
		if (game && !config_key_per_game(key)) {
			fprintf(stderr, "%s: '%s' is for all games: ignored here\n", path, key);
			continue;
		}
		if (game && cli_has(key)) continue; /* (given on the command line: that wins) */
		/* saved before #273: a length (paced, 1.5, 1, 0.5) or off, for a band that was all there was.
		 * Random plays now, for Off too (the owner, Dec 28, 2026); Off chosen since is "none" and stays */
		if (!strcmp(key, "game_start_animation") && (!strcmp(val, "paced") || !strcmp(val, "off") || isdigit((unsigned char) val[0]))) val = "random";
		if (!set_option(c, key, val)) {
			fprintf(stderr, "%s: unknown option '%s'\n", path, key);
		} else {
			++applied;
			if (!game && !strcmp(key, "ra_password")) snprintf(c->raPasswordFrom, sizeof(c->raPasswordFrom), "%s", val[0] ? path : "");
			if (!game && !strcmp(key, "steamgriddb_key")) snprintf(c->sgdbKeyFrom, sizeof(c->sgdbKeyFrom), "%s", val[0] ? path : "");
		}
	}
	memset(line, 0, sizeof(line)); /* (a password or key read) */
	fclose(f);
	return applied;
}

bool config_set_option(Config* c, const char* key, const char* val) {
	return set_option(c, key, val);
}

void config_load_file(Config* c, const char* path) {
	load_file(c, path, false);
}

int config_load_game_file(Config* c, const char* path) {
	return load_file(c, path, true);
}

bool config_parse_args(Config* c, int argc, char** argv) {
	for (int i = 1; i < argc; ++i) {
		const char* a = argv[i];
		if (!strcmp(a, "-h") || !strcmp(a, "--help")) {
			return false;
		}
		if (!strncmp(a, "--", 2)) {
			char key[64];
			const char* eq = strchr(a, '=');
			const char* val = "1";
			size_t len = eq ? (size_t) (eq - a - 2) : strlen(a + 2);
			if (len >= sizeof(key)) len = sizeof(key) - 1;
			memcpy(key, a + 2, len);
			key[len] = 0;
			for (char* k = key; *k; ++k) {
				if (*k == '-') *k = '_';
			}
			if (eq) {
				val = eq + 1;
			} else if (!strncmp(key, "no_", 3)) {
				memmove(key, key + 3, strlen(key + 3) + 1);
				val = "0";
			}
			if (!set_option(c, key, val)) {
				fprintf(stderr, "unknown option %s\n", a);
				return false;
			}
			if (!strcmp(key, "ra_password")) c->raPasswordFrom[0] = 0; /* (the command line's: no file to take it out of) */
			if (!strcmp(key, "steamgriddb_key")) c->sgdbKeyFrom[0] = 0;
			if (nCliKeys < (int) (sizeof(cliKeys) / sizeof(cliKeys[0]))) snprintf(cliKeys[nCliKeys++], sizeof(cliKeys[0]), "%s", key);
		} else {
			snprintf(c->rom, sizeof(c->rom), "%s", a);
		}
	}
	return true;
}

void config_usage(const char* argv0) {
	fprintf(stderr,
	        "RetroDS " RETRODS_VERSION "\n"
	        "usage: %s [options] [game]\n"
	        "\n"
	        "Without a game, opens the game library (games found in --rom-dir).\n"
	        "\n"
	        "Options (also accepted as key=value lines in retrods.cfg):\n"
	        "  --rom-dir=DIR[:DIR]    library folders (/storage/roms/snes)\n"
	        "  --rom-dir-psx=DIR      the PlayStation games' folder (default: a psx folder beside snes)\n"
	        "  --cheat-dir=DIR[:DIR]  RetroArch .cht folders (/config/retroarch/cheats:...)\n"
	        "  --patch-dir=DIR        patches, a folder per game (default: patches beside the app)\n"
	        "  --screenshot-dir=DIR   where Take Screenshot saves (/storage/roms/screenshots)\n"
	        "  --layout=auto|span-h|span-v|dual|single   screen arrangement (auto)\n"
	        "  --swap                 show the map on the first screen\n"
	        "  --touch-screen=first|second   which screen has the touch panel (second)\n"
	        "  --touch-map=window|screen     touch coordinates span the window or one screen\n"
	        "  --scale=integer|fit|stretch      game scaling (integer)\n"
	        "  --map-scale=integer|fit|stretch  map scaling (integer)\n"
	        "  --scale=fit            fill the screen width (keeps the aspect ratio)\n"
	        "  --shader=NAME          off, scanlines (a pattern over every pixel;\n"
	        "                         --lcd-strength=0..100), or a CRT shader on the\n"
	        "                         game's screen: crt-gdv-mini, crt-pi, zfast-crt\n"
	        "  --smooth               plain linear filtering\n"
	        "  --vsync                sync presentation to the display\n"
	        "  --no-map               disable the map screen\n"
	        "  --ab-swap              SNES A on the bottom face button (and X on the left)\n"
	        "  --hotkey=home|select|start|l3   the hotkey button, held with another for a shortcut\n"
	        "  --hotkey-quit=BUTTON (and -save-state, -load-state, -quick-menu, -swap-screens, -shader)\n"
	        "                         each shortcut's button (a, b, x, y, l, r, l2, r2, select,\n"
	        "                         start, l3, up, down, left, right) or none\n"
	        "  --menu-combo=select+start|none   buttons that open the menu together (none)\n"
	        "  --home-button=N        raw joystick button that acts as HOME (see RETRODS_DEBUG=1 log)\n"
	        "  --no-auto-resume       don't save on exit / resume on launch\n"
	        "  --no-save-on-quit      don't save a resume point on quitting (--no-auto-load: don't load it)\n"
	        "  --show-fps\n"
	        "  --no-sway              don't ask sway to span both outputs\n"
	        "  --audio-latency=MS     (64)\n"
	        "  --audio-auto=0|1       raise the sound delay when the sound keeps running dry (1)\n"
	        "  --ff-speed=N|max       fast-forward multiplier (3)\n"
	        "  --save-dir=DIR         battery saves (next to the ROM)\n"
	        "  --state-dir=DIR        save states and thumbnails (<data folder>/states)\n"
	        "  --data-dir=DIR         RetroDS's data folder: states, cheats, overlays, logos...\n"
	        "                         (the app's folder; best set in data-folder.cfg there)\n"
	        "\n"
	        "Testing: --load-state=FILE --quit-after=TICKS --input-script=FILE\n"
	        "  script lines: 'TICK TOKEN' with TOKEN a button combo held until the next\n"
	        "  line (A+RIGHT, -), HOME, TAP:x,y (0..1 window coords), SHOT:file.bmp, QUIT\n",
	        argv0);
}

/* ---------------------------------------------------------------- settings table */

#define OFFB(f) offsetof(Config, f), sizeof(((Config*) 0)->f)
#define ARR(a) a, (int) (sizeof(a) / sizeof(a[0]))
/* (Game's own, the level's background moving with it, isn't offered for now: the owner, Dec 2, 2026) */
static const SettingChoice chSmwBackdrop[] = { { "pattern", "Pattern", 0 }, { "sea", "Sea", 0 }, { "black", "Black", 0 } };
static const SettingChoice chShowHide[] = { { "0", "Show", 0 }, { "1", "Hide", 1 } };
static const SettingChoice chSmwPanels[] = { { "black", "Black", 0 }, { "cream", "Cream", 0 } };
static const SettingChoice chYiBackground[] = { { "chalk", "Chalkboard", 0 }, { "black", "Black", 0 } };
static const SettingChoice chRecvBackdrop[] = { { "black", "Black", 0 }, { "grid", "Map grid", 0 } };
static const SettingChoice chDkc3Backdrop[] = { { "tv", "Television", 0 }, { "mountains", "Mountains", 0 }, { "select", "File select", 0 }, { "world", "World map", 0 } };
static const SettingChoice chTheme[] = { { "dark", "Dark", 0 }, { "light", "Light", 1 } };
static const SettingChoice chOpenOn[] = { { "consoles", "Consoles", 0 }, { "games", "Games", 0 } };
static const SettingChoice chAccent[] = {
	{ "auto", "Automatic", 0 },
	{ "red", "Red", 0 }, { "purple", "Purple", 0 }, { "blue", "Blue", 0 }, { "teal", "Teal", 0 }, { "green", "Green", 0 }, { "orange", "Orange", 0 }, { "pink", "Pink", 0 },
};
static const SettingChoice chStartAnim[] = { { "console", "Console", 0 }, { "disc", "Disc or cartridge", 0 }, { "wipe", "Wipe", 0 }, { "random", "Random", 0 }, { "none", "Off", 0 } };
static const SettingChoice chRaBanner[] = { { "card", "Card", 0 }, { "pill", "Pill", 0 }, { "corner", "Corner card", 0 } };
static const SettingChoice chRaBannerPos[] = { { "top_left", "Top left", 0 },       { "top_center", "Top center", 0 },       { "top_right", "Top right", 0 },
                                               { "bottom_left", "Bottom left", 0 }, { "bottom_center", "Bottom center", 0 }, { "bottom_right", "Bottom right", 0 } };
static const SettingChoice chRaPage[] = { { "list", "List", 0 }, { "grid", "Grid", 0 } };
static const SettingChoice chRaSound[] = { { "off", "Off", 0 }, { "green", "Green", 0 }, { "blue", "Blue", 0 } };
static const SettingChoice chOnOff[] = { { "0", "Off", 0 }, { "1", "On", 1 } };
static const SettingChoice chPauseMenu[] = { { "compact", "Compact", 0 }, { "gallery", "Gallery", 0 } };
static const SettingChoice chSgdbLayout[] = { { "fill", "Fill", 0 }, { "banner", "Banner", 0 } };
static const SettingChoice chSgdbBrandSize[] = { { "100", "Large", 100 }, { "80", "Medium", 80 }, { "65", "Small", 65 } };
static const SettingChoice chSgdbBrand[] = { { "on", "On", 0 }, { "off", "Off", 0 } };
static const SettingChoice chSgdbLogo[] = { { "left", "Bottom left", 0 }, { "bottomcentre", "Bottom center", 0 }, { "bottomright", "Bottom right", 0 },
	                                            { "centre", "Center", 0 },
	                                            { "topleft", "Top left", 0 }, { "topcentre", "Top center", 0 }, { "right", "Top right", 0 } };
static const SettingChoice chSgdbLogoSize[] = { { "70", "Smaller", 70 }, { "85", "Small", 85 }, { "100", "Medium", 100 }, { "125", "Large", 125 }, { "150", "Larger", 150 } };
static const SettingChoice chShown[] = { { "0", "Supported games only", 0 }, { "1", "All games", 1 } };
static const SettingChoice chTags[] = { { "0", "Plain", 0 }, { "1", "With tags, like (USA)", 1 } };
static const SettingChoice chScale[] = { { "4:3", "4:3", 0 }, { "integer", "Pixel Perfect", 0 } };
static const SettingChoice chMapScale[] = { { "integer", "Pixel Perfect", 0 }, { "fit", "Fit", 0 } };
static const SettingChoice chShader[] = {
	/* (gdv-mini first: the owner's pick, Dec 24, 2026; the CRT ones a trial, #229) */
	{ N_("off"), "Off", SH_OFF },
	{ "crt-gdv-mini", "CRT gdv-mini", SH_CRT_GDV_MINI }, { "crt-pi", "CRT pi", SH_CRT_PI }, { "zfast-crt", "CRT zfast", SH_CRT_ZFAST },
	{ "scanlines", "Basic scanlines", SH_SCANLINES },
};
static const SettingChoice chSwap[] = { { "0", "Top screen", 0 }, { "1", "Bottom screen", 1 } };
static const SettingChoice chGap[] = { { "auto", "Automatic", -1 }, { "0", "None", 0 }, { "5", "5 mm", 5 }, { "10", "10 mm", 10 }, { "15", "15 mm", 15 },
	                                     { "20", "20 mm", 20 }, { "25", "25 mm", 25 }, { "30", "30 mm", 30 }, { "35", "35 mm", 35 }, { "40", "40 mm", 40 } };
static const SettingChoice chOverlays[] = { { N_("off"), "Off", OVL_OFF }, { "both", "Both screens", OVL_BOTH }, { "top", "Top screen", OVL_TOP }, { "bottom", "Bottom screen", OVL_BOTTOM } };
static const SettingChoice chOvlStyle[] = { { "generated", "Generated", OVM_GENERATED }, { "custom", "Custom", OVM_CUSTOM } };
static const SettingChoice chFace[] = {
	/* (the RetroPad's buttons: a Super Nintendo's by name, a PlayStation's by
	 * the same place, its symbols drawn by textfont.c) */
	{ "a", "SNES A / PSX \u25CB", 0 }, { "b", "SNES B / PSX \u2715", 0 }, { "x", "SNES X / PSX \u25B3", 0 }, { "y", "SNES Y / PSX \u25A1", 0 },
	{ "l", "SNES L / PSX L1", 0 }, { "r", "SNES R / PSX R1", 0 }, { "l2", "PSX L2", 0 }, { "r2", "PSX R2", 0 },
	{ "up", "Up", 0 }, { "down", "Down", 0 }, { "left", "Left", 0 }, { "right", "Right", 0 }, { "start", "Start", 0 },
	{ "select", "Select", 0 }, { "turbo_a", "Turbo SNES A / PSX \u25CB", 0 }, { "turbo_b", "Turbo SNES B / PSX \u2715", 0 }, { "none", "Nothing", 0 },
};
static const SettingChoice chTurbo[] = { { "10", "Slow (10 a second)", 10 }, { "15", "Medium (15 a second)", 15 }, { "20", "Fast (20 a second)", 20 } };
static const SettingChoice chFF[] = { { N_("off"), "Off", 0 }, { "2", "2x", 2 }, { "3", "3x", 3 }, { "4", "4x", 4 }, { "5", "5x", 5 }, { "max", "As fast as it goes", 0 } };
static const SettingChoice chClipFps[] = { { "30", "30 fps", 30 }, { "60", "60 fps", 60 } };
static const SettingChoice chClip[] = { { "0", "Off", 0 }, { "15", "15 s", 15 }, { "30", "30 s", 30 }, { "60", "1 minute", 60 } };
static const SettingChoice chRewind[] = { { "10", "10 s", 10 }, { "15", "15 s", 15 }, { "30", "30 s", 30 }, { "60", "1 minute", 60 }, { "120", "2 minutes", 120 }, { "300", "5 minutes", 300 } };
/* (to 2, the default: the owner, Dec 17, 2026. These games answer a press in 3 or 4 frames of their own, and the Duo holds bsnes at full speed to 2) */
/* (Flycast's internal resolution: the game's 3D drawn finer; 1440 x 1080 is the Duo's top screen pixel for pixel) */
static const SettingChoice chDcRes[] = { { "480", "640 x 480, the console's", 480 }, { "720", "960 x 720", 720 }, { "960", "1280 x 960", 960 }, { "1080", "1440 x 1080", 1080 }, { "1440", "1920 x 1440", 1440 } };
static const SettingChoice chDcAniso[] = { { "0", "Off", 0 }, { "2", "2x", 2 }, { "4", "4x", 4 }, { "8", "8x", 8 }, { "16", "16x", 16 } };
static const SettingChoice chDcCable[] = { { "0", "Television", 0 }, { "1", "VGA", 1 } };
static const SettingChoice chDcRegion[] = { { "0", "USA", 0 }, { "1", "Japan", 1 }, { "2", "Europe", 2 } };
static const SettingChoice chDcVmu[] = { { "1", "1x, the real VMU's size", 1 }, { "2", "2x", 2 }, { "0", "Largest", 0 } };
static const SettingChoice chRunAhead[] = { { "0", "Off", 0 }, { "1", "1 frame", 1 }, { "2", "2 frames", 2 } };
static const SettingChoice chLatency[] = { { "32", "32 ms", 32 }, { "64", "64 ms", 64 }, { "96", "96 ms", 96 }, { "128", "128 ms", 128 }, { "192", "192 ms", 192 } };
static const SettingChoice chPerf[] = { { "system", "Let the system decide", 0 }, { "max", "Set to max", 1 } };
/* Automatic, English, then every catalogue by its own name (i18n_data.h: made from assets/i18n/*.po) */
static const SettingChoice chLanguage[] = { { "auto", "Automatic", 0 }, { "en", "English", 0 }, I18N_CHOICES };

static const Setting settingsTable[] = {
	{ "language", "Language", SF_STR, OFFB(language), ARR(chLanguage), 0, 0, 0, NULL, "Automatic follows the system. Text that isn't translated yet stays in English." },
	{ "rom_dir_xbox", "Xbox games", SF_DIR, OFFB(xboxDir), NULL, 0, 0, 0, 0, NULL, "The folder your Xbox games (.xiso or .iso) are in. RetroDS passes it to RetroDX, which sets up and starts NFL 2K5." }, /* (Beta: the owner, Dec 13, 2026, #128) */
	{ "show_all", "Games shown", SF_BOOL, OFFB(showAll), ARR(chShown), 0, 0, 0, NULL, "Games without second-screen support play on one screen." },
	{ "name_tags", "Game names (list view)", SF_BOOL, OFFB(nameTags), ARR(chTags), 0, 0, 0, NULL, "Tags in a ROM's file name, like (USA) or (En,Fr,De)." },
	{ "save_on_quit", "Save on quit", SF_BOOL, OFFB(autoSave), ARR(chOnOff), 0, 0, 0, NULL, "Closing a game saves where you are." },
	{ "auto_load", "Auto-load", SF_BOOL, OFFB(autoLoad), ARR(chOnOff), 0, 0, 0, NULL, "Starting a game picks up where you closed it (Save on quit off: from your newest slot)." },
	{ "quick_bar_hint", "Menu hint", SF_BOOL, OFFB(barHint), ARR(chOnOff), 0, 0, 0, NULL, "\"Tap the screen to open the menu\" at a game's start." },
	{ "steamgriddb", "SteamGridDB art", SF_BOOL, OFFB(sgdbOn), ARR(chOnOff), 0, 0, 0, NULL, "Art from steamgriddb.com, with your own API key. Y on the game list picks a game's art." },
	{ "launchbox", "Disc and cartridge art", SF_BOOL, OFFB(launchbox), ARR(chOnOff), 0, 0, 0, NULL, "The printed disc or cartridge label of each of your games, for its start animation, from the LaunchBox Games Database, and the consoles' logos, from Wikimedia Commons. Each is downloaded once and kept." },
	{ "haptics", "Haptics", SF_BOOL, OFFB(haptics), ARR(chOnOff), 0, 0, 0, NULL, "A light tick as you move through the menus." },
	{ "open_on", "RetroDS opens on", SF_STR, OFFB(openOn), ARR(chOpenOn), 0, 0, 0, NULL, "Consoles: the one used last, A goes into its games. Games: the list, on the tab used last." },
	{ "pause_menu", "Pause menu", SF_STR, OFFB(pauseMenu), ARR(chPauseMenu), 0, 0, 0, NULL, "Compact: one slot's picture and lists. Gallery: a strip of every slot's picture." },
	{ "steamgriddb_layout", "Top screen art", SF_STR, OFFB(sgdbLayout), ARR(chSgdbLayout), 0, 0, 0, NULL, "Fill: the art covers the top screen, sides cut off. Banner: all of it across the top. Only on games with a SteamGridDB hero." },
	{ "steamgriddb_logo", "Game logo position", SF_STR, OFFB(sgdbLogo), ARR(chSgdbLogo), 0, 0, 0, NULL, "Where the game's logo goes. It moves aside for RetroDS's logo and the save-state picture." },
	{ "steamgriddb_bounce", "Game logo bounce", SF_BOOL, OFFB(sgdbBounce), ARR(chOnOff), 0, 0, 0, NULL, "The game's logo bobs gently over the art on the top screen." },
	{ "steamgriddb_tiles", "Game list art tiles", SF_BOOL, OFFB(sgdbTiles), ARR(chOnOff), 0, 0, 0, NULL, "In the grid view, each game's tile is its art with its logo where Game logo position puts it." },
	{ "steamgriddb_logo_size", "Game logo size", SF_INT, OFFB(sgdbLogoSize), ARR(chSgdbLogoSize), 0, 0, 0, NULL, "How big the game's logo is over the art." },
	{ "steamgriddb_save", "Save-state picture", SF_BOOL, OFFB(sgdbSave), ARR(chOnOff), 0, 0, 0, NULL, "The picture of where you left off, in the corner of the art." },
	{ "steamgriddb_brand_size", "RetroDS logo size", SF_INT, OFFB(sgdbBrandSize), ARR(chSgdbBrandSize), 0, 0, 0, NULL, "RetroDS's own logo over the art. Large: as without SteamGridDB." },
	{ "steamgriddb_brand", "RetroDS logo", SF_STR, OFFB(sgdbBrand), ARR(chSgdbBrand), 0, 0, 0, NULL, "RetroDS's own logo at the top left, over the art." },

	{ "scale", "Game screen scale", SF_STR, OFFB(scale), ARR(chScale), 0, 0, 0, NULL, "4:3: as on a TV. Pixel Perfect: square pixels at a whole size, the sharpest." },
	{ "map_scale", "Second screen scale", SF_STR, OFFB(mapScale), ARR(chMapScale), 0, 0, 0, NULL, "How the map or logo fills its screen." },
	{ "shader", "Shader", SF_INT, OFFB(shader), ARR(chShader), 0, 0, 0, NULL, "Basic scanlines: a pattern over both screens. CRT: both screens drawn as an old television's." },
	{ "lcd_strength", "Pattern strength", SF_INT, OFFB(lcdStrength), NULL, 0, 0, 100, 5, "%", "How dark the scanlines are." },

	{ "swap", "Game screen", SF_BOOL, OFFB(swap), ARR(chSwap), 0, 0, 0, NULL, "Which screen the game is on." },
	{ "screen_gap_mm", "Gap between screens", SF_INT, OFFB(screenGapMm), ARR(chGap), 0, 0, 0, NULL, "So what passes from one screen to the other lines up. Automatic: the device's, if known." },
	{ "overlays", "Overlays", SF_INT, OFFB(overlays), ARR(chOverlays), 0, 0, 0, NULL, "A frame around the picture, and on which screens." },
	{ "overlay_style", "Overlay style", SF_INT, OFFB(overlayMode), ARR(chOvlStyle), 0, 0, 0, NULL, "Generated: RetroDS's bezel in your colors. Custom: your own PNGs in the overlays folder." },
	{ "bezel_logo", "Bezel logo", SF_BOOL, OFFB(bezelLogo), ARR(chOnOff), 0, 0, 0, NULL, "The RetroDS logo in the generated bezel." },
	{ "show_fps", "Show FPS", SF_BOOL, OFFB(showFps), ARR(chOnOff), 0, 0, 0, NULL, "Frames a second above the game, all the time." },

	{ "smw_backdrop", "Second screen backdrop", SF_STR, OFFB(smwBackdrop), ARR(chSmwBackdrop), 0, 0, 0, NULL, "Behind the panels: the overworld border's pattern, the overworld's sea, or black." },
	{ "smw_panels", "Second screen panels", SF_STR, OFFB(smwPanels), ARR(chSmwPanels), 0, 0, 0, NULL, "Inside the second screen's panels." },
	{ "smw_hide_status", "Game screen status bar", SF_BOOL, OFFB(smwHideStatus), ARR(chShowHide), 0, 0, 0, NULL, "Hide: the score, time and lives only on the second screen, the level to the top." },
	{ "dkc_hide_counters", "Game screen counters", SF_BOOL, OFFB(dkcHideCounters), ARR(chShowHide), 0, 0, 0, NULL, "Hide: bananas, KONG letters, tokens and lives only on the second screen." },
	{ "dkc2_hide_counters", "Game screen counters", SF_BOOL, OFFB(dkc2HideCounters), ARR(chShowHide), 0, 0, 0, NULL, "Hide: bananas, KONG letters, coins and lives only on the second screen." },
	{ "dkc3_backdrop", "Second screen backdrop", SF_STR, OFFB(dkc3Backdrop), ARR(chDkc3Backdrop), 0, 0, 0, NULL, "Behind the second screen's pages: Wrinkly's television, snowy mountains, the file select's shelves, or the map of the world you're in." },
	{ "dkc3_hide_counters", "Game screen counters", SF_BOOL, OFFB(dkc3HideCounters), ARR(chShowHide), 0, 0, 0, NULL, "Hide: bananas, KONG letters, coins and lives only on the second screen." },
	{ "yi_background", "Second screen backdrop", SF_STR, OFFB(yiBackground), ARR(chYiBackground), 0, 0, 0, NULL, "Behind the second screen's pages: the game's chalkboard in its wooden frame, or black." },
	{ "recv_backdrop", "Second screen backdrop", SF_STR, OFFB(recvBackdrop), ARR(chRecvBackdrop), 0, 0, 0, NULL, "Behind the map, the items and the VMU: black, or the grid of the game's own map." },
	{ "dc_resolution", "Picture resolution", SF_INT, OFFB(dcResolution), ARR(chDcRes), 0, 0, 0, NULL, "How finely the game's 3D is drawn. Higher is sharper and more work for the device." },
	{ "dc_anisotropic", "Anisotropic filtering", SF_INT, OFFB(dcAniso), ARR(chDcAniso), 0, 0, 0, NULL, "Sharper ground and walls seen at a slant. From the game's next start." },
	{ "dc_widescreen", "Widescreen", SF_BOOL, OFFB(dcWide), ARR(chOnOff), 0, 0, 0, NULL, "The game drawn 16:9. Not every game takes it well." },
	{ "dc_vga", "Cable", SF_BOOL, OFFB(dcVga), ARR(chDcCable), 0, 0, 0, NULL, "What the game is told is plugged in. VGA is sharper in most games; a few refuse it. From the game's next start." },
	{ "dc_region", "Region", SF_INT, OFFB(dcRegion), ARR(chDcRegion), 0, 0, 0, NULL, "The console's region, for a disc from another one. From the game's next start." },
	{ "dc_vmu_size", "VMU size", SF_INT, OFFB(dcVmuSize), ARR(chDcVmu), 0, 0, 0, NULL, "How large the VMU's screen is on the second screen." },
	{ "dc_game_screen", "Game screen", SF_BOOL, OFFB(dcBottom), ARR(chSwap), 0, 0, 0, NULL, "Which screen the game is on. Dreamcast games have their own choice: the top screen until you change it." },
	{ "drill_shaft", "Shaft above", SF_BOOL, OFFB(drillShaft), ARR(chOnOff), 0, 0, 0, NULL, "The shaft above you on the upper screen, with the game below. Off: the VMU, and as hard as on the console." },
	{ "drill_gap_mm", "Gap between screens", SF_INT, OFFB(drillGapMm), ARR(chGap), 0, 0, 0, NULL, "None: the shaft goes straight on from one screen to the other. Automatic: it goes on behind the hinge, as wide as the device's." },
	{ "drill_game_screen", "Game screen", SF_BOOL, OFFB(drillBottom), ARR(chSwap), 0, 0, 0, NULL, "Which screen this game is on. The shaft above you needs it on the bottom one." },
	{ "dc_controller", "Controller window", SF_BOOL, OFFB(dcPad), ARR(chOnOff), 0, 0, 0, NULL, "The VMU in its window in the controller. Off: the VMU's screen alone, on black." },
	{ "yi_crying", "Baby Mario's crying", SF_BOOL, OFFB(yiCrying), ARR(chOnOff), 0, 0, 0, NULL, "Off: Baby Mario doesn't cry in his bubble. The countdown still beeps." },
	{ "yi_beeps", "Countdown beeps", SF_BOOL, OFFB(yiBeeps), ARR(chOnOff), 0, 0, 0, NULL, "Off: no beep as the star countdown drops." },
	{ "ff6_party_list", "Party list on the game screen", SF_BOOL, OFFB(ff6PartyList), ARR(chOnOff), 0, 0, 0, NULL, "Off: the game's own battle windows stay on the game screen." },
	{ "smw_run_meter", "Run meter", SF_BOOL, OFFB(smwRunMeter), ARR(chOnOff), 0, 0, 0, NULL, "How close Mario is to full speed and to taking off, as in Super Mario Bros. 3." },
	{ "theme", "Light/dark mode", SF_BOOL, OFFB(lightTheme), ARR(chTheme), 0, 0, 0, NULL, "Dark or light menus and game list." },
	{ "accent", "Color", SF_STR, OFFB(accent), ARR(chAccent), 0, 0, 0, NULL, "The menus' color for what's selected. Automatic: each console's own." },
	{ "game_start_animation", "Game start animation", SF_STR, OFFB(startAnim), ARR(chStartAnim), 0, 0, 0, NULL,
	  "What you see when a game starts and closes. Console: its disc or cartridge goes into its console. Wipe: a band of color. Random: Console, or Disc or cartridge." },
	{ "easter_eggs", "Easter Eggs", SF_BOOL, OFFB(easterEggs), ARR(chOnOff), 0, 0, 0, NULL, "Small surprises, once in a while." },
	{ "ra_banner_style", "Banner style", SF_STR, OFFB(raBannerStyle), ARR(chRaBanner), 0, 0, 0, NULL,
	  "How RetroAchievements' notices look. Card: the badge, the title and the description. Pill: one line. Corner card: larger, with the set's progress." },
	{ "ra_banner_position", "Banner position", SF_STR, OFFB(raBannerPos), ARR(chRaBannerPos), 0, 0, 0, NULL,
	  "Where RetroAchievements' notices show on the second screen." },
	{ "ra_page", "Achievements page", SF_STR, OFFB(raPage), ARR(chRaPage), 0, 0, 0, NULL,
	  "The pause menu's Achievements. List: rows, the selected one large on the second screen. Grid: the badges." },
	{ "ra_unlock_sound_common", "Unlock sound (common)", SF_STR, OFFB(raSoundCommon), ARR(chRaSound), 0, 0, 0, NULL,
	  "The sound when you unlock an achievement. Green and Blue are two sets of sounds." },
	{ "ra_unlock_sound_rare", "Unlock sound (rare)", SF_STR, OFFB(raSoundRare), ARR(chRaSound), 0, 0, 0, NULL,
	  "The sound when it's a rare one: fewer than 1 in 10 players have it." },
	{ "left_stick_dpad", "Left stick as D-pad", SF_BOOL, OFFB(leftStickDpad), ARR(chOnOff), 0, 0, 0, NULL, "Off: the left stick does nothing in games." },
	{ "button_right", "Right button", SF_STR, OFFB(faceBtn[0]), ARR(chFace), 0, 0, 0, NULL, "What the right face button gives the game." },
	{ "button_bottom", "Bottom button", SF_STR, OFFB(faceBtn[1]), ARR(chFace), 0, 0, 0, NULL, "What the bottom face button gives the game." },
	{ "button_top", "Top button", SF_STR, OFFB(faceBtn[2]), ARR(chFace), 0, 0, 0, NULL, "What the top face button gives the game." },
	{ "button_left", "Left button", SF_STR, OFFB(faceBtn[3]), ARR(chFace), 0, 0, 0, NULL, "What the left face button gives the game." },
	{ "button_l", "L1 button", SF_STR, OFFB(faceBtn[4]), ARR(chFace), 0, 0, 0, NULL, "What the L1 shoulder button gives the game." },
	{ "button_r", "R1 button", SF_STR, OFFB(faceBtn[5]), ARR(chFace), 0, 0, 0, NULL, "What the R1 shoulder button gives the game." },
	{ "button_l2", "L2 button", SF_STR, OFFB(faceBtn[10]), ARR(chFace), 0, 0, 0, NULL, "What L2 gives the game. In Super Nintendo games it rewinds." },
	{ "button_r2", "R2 button", SF_STR, OFFB(faceBtn[11]), ARR(chFace), 0, 0, 0, NULL, "What R2 gives the game. In Super Nintendo games it fast-forwards." },
	{ "button_dpad_up", "D-pad up", SF_STR, OFFB(faceBtn[6]), ARR(chFace), 0, 0, 0, NULL, "What D-pad up gives the game." },
	{ "button_dpad_down", "D-pad down", SF_STR, OFFB(faceBtn[7]), ARR(chFace), 0, 0, 0, NULL, "What D-pad down gives the game." },
	{ "button_dpad_left", "D-pad left", SF_STR, OFFB(faceBtn[8]), ARR(chFace), 0, 0, 0, NULL, "What D-pad left gives the game." },
	{ "button_dpad_right", "D-pad right", SF_STR, OFFB(faceBtn[9]), ARR(chFace), 0, 0, 0, NULL, "What D-pad right gives the game." },
	{ "turbo_rate", "Turbo speed", SF_INT, OFFB(turboRate), ARR(chTurbo), 0, 0, 0, NULL, "How fast the turbo buttons press." },

	{ "match_display", "Match display rate", SF_BOOL, OFFB(matchDisplay), ARR(chOnOff), 0, 0, 0, NULL, "Run at the display's rate: no small regular stutter." },
	{ "frame_buffer", "Frame buffer", SF_BOOL, OFFB(frameBuffer), ARR(chOnOff), 0, 0, 0, NULL, "Smoother video, one frame more input delay." },
	{ "run_ahead", "Run-ahead", SF_INT, OFFB(runAhead), ARR(chRunAhead), 0, 0, 0, NULL, "Less input delay, more work for the device. Frame buffer is off with it." },
	{ "rewind", "Rewind", SF_BOOL, OFFB(rewind), ARR(chOnOff), 0, 0, 0, NULL, "Hold L2 to go back in time (Super Nintendo games)." },
	{ "rewind_seconds", "Rewind length", SF_INT, OFFB(rewindSeconds), ARR(chRewind), 0, 0, 0, N_(" s"), "How far back it goes." },
	{ "clip_seconds", "Video clips", SF_INT, OFFB(clipSeconds), ARR(chClip), 0, 0, 0, NULL, "How much a saved clip keeps, both screens and the sound, in Pictures/RetroDS." },
	{ "clip_fps", "Clip frame rate", SF_INT, OFFB(clipFps), ARR(chClipFps), 0, 0, 0, NULL, "60 fps: smoother clips, bigger files, more work for the device." },
	{ "fast_forward", "Fast forward", SF_FF, OFFB(fastForward), ARR(chFF), 0, 0, 0, NULL, "Hold R2 to play faster (Super Nintendo games)." },
	{ "audio_latency", "Sound delay", SF_INT, OFFB(audioLatency), ARR(chLatency), 0, 0, 0, N_(" ms"), "Raise it if the sound crackles." },
	{ "performance", "Performance", SF_BOOL, OFFB(perfMax), ARR(chPerf), 0, 0, 0, NULL, "Max: full speed, a warmer device and a shorter battery." },

};

const Setting* config_setting(const char* key) {
	for (size_t i = 0; i < sizeof(settingsTable) / sizeof(settingsTable[0]); ++i)
		if (!strcmp(settingsTable[i].key, key)) return &settingsTable[i];
	return NULL;
}

/* what a face button gives the game with nothing chosen: the pad's own
 * layout, as game.c's fb_default */
static const char* face_default(const Config* c, int i) {
	(void) c;
	static const char* const own[FACE_BUTTONS] = { "a", "b", "x", "y", "l", "r", "up", "down", "left", "right", "l2", "r2" };
	return own[i];
}

int config_setting_index(const Config* c, const Setting* s) {
	const char* p = (const char*) c + s->off;
	if (s->field == SF_DIR) return -1;
	if (s->field == SF_FF) {
		if (!c->fastForward) return 0;
		return c->ffSpeed <= 0 ? 5 : c->ffSpeed < 2 ? 1 : c->ffSpeed > 5 ? 5 : c->ffSpeed - 1;
	}
	if (s->field == SF_STR) {
		const char* v = p;
		if (!strncmp(s->key, "button_", 7) && !*v) {
			v = face_default(c, (int) ((s->off - offsetof(Config, faceBtn)) / sizeof(c->faceBtn[0])));
		}
		for (int i = 0; i < s->nChoices; ++i)
			if (!strcasecmp(v, s->choices[i].value)) return i;
		return -1;
	}
	int v = s->field == SF_BOOL ? (int) *(const bool*) p : *(const int*) p;
	for (int i = 0; i < s->nChoices; ++i)
		if (s->choices[i].ival == v) return i;
	return -1;
}

bool ui_known_gap(const char** device, int* mm); /* (ui.c: the device's own gap between its screens, where known) */

void config_setting_text(const Config* c, const Setting* s, char* out, size_t n) {
	int i = config_setting_index(c, s);
	/* Gap between screens on Automatic: which device's gap that is, where
	 * it's known ("Automatic (Duo: 25 mm)"; the owner, Dec 9, 2026) */
	const char* device;
	int mm;
	if (s->field == SF_DIR) {
		/* a folder: its own name, the last part of its path */
		const char* d = (const char*) c + s->off, * t = strrchr(d, '/');
		snprintf(out, n, "%s", !d[0] ? tr("Not chosen") : t && t[1] ? t + 1 : d);
		return;
	}
	if (i >= 0 && s->choices == chGap && s->choices[i].ival == -1 && ui_known_gap(&device, &mm)) {
		snprintf(out, n, "%s (%s: %d mm)", tr(s->choices[i].label), device, mm);
		return;
	}
	if (i >= 0) {
		const char* label = s->choices[i].label;
		/* (a machine-translated language's name ends with " (machine translated)", tools/i18n.py: that
		 * note is said in the language in use) */
		static const char note[] = " (machine translated)";
		size_t len = strlen(label), nl = sizeof(note) - 1;
		if (len > nl && !strcmp(label + len - nl, note))
			snprintf(out, n, "%.*s (%s)", (int) (len - nl), label, tr("machine translated"));
		else
			snprintf(out, n, "%s", label);
	} else if (s->field == SF_INT) {
		snprintf(out, n, "%d%s", *(const int*) ((const char*) c + s->off), s->unit ? s->unit : "");
	} else {
		snprintf(out, n, "?");
	}
}

static void setting_set_index(Config* c, const Setting* s, int i) {
	char* p = (char*) c + s->off;
	const SettingChoice* ch = &s->choices[i];
	if (s->field == SF_BOOL) *(bool*) p = ch->ival != 0;
	else if (s->field == SF_INT) *(int*) p = ch->ival;
	else if (s->field == SF_STR) snprintf(p, s->size, "%s", ch->value);
	else if (s->field == SF_FF) {
		c->fastForward = i != 0;
		if (i) c->ffSpeed = i == 5 ? 0 : i + 1;
	}
}

bool config_setting_step(Config* c, const Setting* s, int dir) {
	if (s->field == SF_DIR) return false; /* (a folder is chosen in the picker, not stepped) */
	if (!s->nChoices) {
		int* v = (int*) ((char*) c + s->off);
		int to = *v + dir * s->step;
		if (to < s->min) to = s->max;
		if (to > s->max) to = s->min;
		if (to == *v) return false;
		*v = to;
		return true;
	}
	int i = config_setting_index(c, s), to;
	if (i < 0 && s->field == SF_INT) {
		/* a number retrods.cfg gave that isn't on the list: the next one up or down */
		int v = *(const int*) ((const char*) c + s->off);
		to = dir > 0 ? 0 : s->nChoices - 1;
		for (int k = 0; k < s->nChoices; ++k) {
			if (dir > 0 && s->choices[k].ival > v) { to = k; break; }
			if (dir < 0 && s->choices[s->nChoices - 1 - k].ival < v) { to = s->nChoices - 1 - k; break; }
		}
	} else {
		to = i < 0 ? 0 : (i + dir + s->nChoices) % s->nChoices;
	}
	if (to == i) return false;
	setting_set_index(c, s, to);
	return true;
}

int config_setting_lines(const Config* c, const Setting* s, char lines[2][2][24]) {
	if (s->field == SF_DIR) return 0; /* (a folder is library.cfg's, and a path doesn't fit here: none) */
	snprintf(lines[0][0], 24, "%s", s->key);
	if (s->field == SF_FF) {
		int i = config_setting_index(c, s);
		snprintf(lines[0][1], 24, "%d", i != 0);
		snprintf(lines[1][0], 24, "ff_speed");
		if (c->ffSpeed <= 0) snprintf(lines[1][1], 24, "max");
		else snprintf(lines[1][1], 24, "%d", c->ffSpeed);
		return 2;
	}
	int i = config_setting_index(c, s);
	if (i >= 0) snprintf(lines[0][1], 24, "%s", s->choices[i].value);
	else snprintf(lines[0][1], 24, "%d", *(const int*) ((const char*) c + s->off));
	return 1;
}

void config_kv_update(const char* path, const char* header, int n, const char* const kv[][2]) {
	/* the file's other lines, as they are */
	char* kept = calloc(1, 1);
	size_t keptLen = 0;
	bool any = false;
	FILE* f = fopen(path, "r");
	if (f) {
		char line[1100];
		while (fgets(line, sizeof(line), f)) {
			char key[64] = "";
			const char* q = line;
			while (isspace((unsigned char) *q)) ++q;
			if (*q && *q != '#' && *q != ';') {
				size_t k = strcspn(q, "= \t\r\n");
				snprintf(key, sizeof(key), "%.*s", (int) (k < 63 ? k : 63), q);
			}
			bool replaced = false;
			for (int i = 0; i < n && key[0]; ++i)
				if (!strcmp(key, kv[i][0])) replaced = true;
			if (replaced) continue;
			size_t l = strlen(line);
			kept = realloc(kept, keptLen + l + 2);
			memcpy(kept + keptLen, line, l);
			keptLen += l;
			if (!l || line[l - 1] != '\n') kept[keptLen++] = '\n';
			kept[keptLen] = 0;
			any = true;
		}
		fclose(f);
	}
	f = fopen(path, "w");
	if (f) {
		if (!any && header) fprintf(f, "%s\n", header);
		fputs(kept, f);
		for (int i = 0; i < n; ++i) fprintf(f, "%s = %s\n", kv[i][0], kv[i][1]);
		fclose(f);
	}
	free(kept);
}

int config_setting_count(void) {
	return (int) (sizeof(settingsTable) / sizeof(settingsTable[0]));
}

const Setting* config_setting_at(int i) {
	return i >= 0 && i < config_setting_count() ? &settingsTable[i] : NULL;
}

void config_setting_copy(Config* dst, const Config* src, const Setting* s) {
	if (s->field == SF_FF) {
		dst->fastForward = src->fastForward;
		dst->ffSpeed = src->ffSpeed;
		return;
	}
	memcpy((char*) dst + s->off, (const char*) src + s->off, s->size);
}

int config_kv_keys(const char* path, int max, char keys[][40]) {
	int n = 0;
	FILE* f = fopen(path, "r");
	if (!f) return 0;
	char line[1100];
	while (n < max && fgets(line, sizeof(line), f)) {
		const char* q = line;
		while (isspace((unsigned char) *q)) ++q;
		if (!*q || *q == '#' || *q == ';') continue;
		size_t k = strcspn(q, "= \t\r\n");
		snprintf(keys[n++], 40, "%.*s", (int) (k < 39 ? k : 39), q);
	}
	fclose(f);
	return n;
}

void config_kv_remove(const char* path, int n, const char* const keys[]) {
	char kept[8192] = "";
	size_t len = 0;
	bool real = false;
	FILE* f = fopen(path, "r");
	if (!f) return;
	char line[1100];
	while (fgets(line, sizeof(line), f)) {
		const char* q = line;
		while (isspace((unsigned char) *q)) ++q;
		bool drop = false;
		if (*q && *q != '#' && *q != ';') {
			size_t k = strcspn(q, "= \t\r\n");
			for (int i = 0; i < n; ++i)
				if (strlen(keys[i]) == k && !strncmp(q, keys[i], k)) drop = true;
			if (!drop) real = true;
		}
		if (drop) continue;
		size_t l = strlen(line);
		if (len + l < sizeof(kept)) memcpy(kept + len, line, l), len += l, kept[len] = 0;
	}
	fclose(f);
	if (!real) {
		remove(path); /* nothing of the game's own left */
		return;
	}
	f = fopen(path, "w");
	if (f) {
		fputs(kept, f);
		fclose(f);
	}
}
