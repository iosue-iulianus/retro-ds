/* The game modules (issue #14): one row a game with a second screen of its
 * own, and one a system for its games without (the system's default). A row
 * says which games it is, what they're called, how the second screen is set
 * up, and gives the play session (game.c) its hooks. The table is
 * modules.c's; a game's row is in its own file (game_sm.c, game_alttp.c ...)
 * beside the functions it names, which nothing else calls.
 *
 * A game's own module inherits from its system's default: a hook it leaves
 * NULL is the default's (module_session). So a Dreamcast game with a module
 * of its own would name only its second screen, and keep the Dreamcast's
 * options, screen setting and picture; where its draw has nothing to show,
 * the default's VMU is drawn.
 *
 * The way in: docs/ARCHITECTURE.md, "Adding or changing a game". */
#ifndef RETRODS_MODULES_H
#define RETRODS_MODULES_H

#include "emu.h"
#include "profiles.h"
#include "system.h"
#include "ui.h"
#include <SDL.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* a save state's RetroDS part, as it's put together (game.c: blob_section) */
typedef struct Blob Blob;

typedef struct GameModule {
	/* ---- which games, and what they're called */
	SysId sys;             /* its system, which names its core (system.h) */
	const char* ids[4];    /* game codes: a ROM's CRC32, a disc's serial. None: its
	                        * system's default, for games with no module of their own */
	const char* name;      /* "Yoshi's Island": logs, the suite's table (tools/games.py) */
	const char* title;     /* the release's title as shown ("Final Fantasy III"): the bug
	                        * report, the game's page, the name where there's no logo,
	                        * SteamGridDB's search. NULL: the file's name */
	const char* helpTitle; /* Help > Supported Games: its line (NULL: not listed) */
	const char* help;      /* ... and what's on its second screen */
	bool secondScreen;     /* has a second screen of its own: in the list without
	                        * Show all games, --supported */
	const struct GameModule* base; /* a changed copy of that game (a romhack): in a session,
	                        * each hook this row leaves NULL, open and close too, is
	                        * base's (module_session); its fields are this row's own */
	const void* variant;   /* what base's hooks are told is this copy's own: base's file
	                        * says what it is (game_alttp.c: an AltKind, alttp_kind.h) */

	/* ---- how its second screen is set up */
	bool logoScreen;       /* the second screen is its from the start: its pages, else the
	                        * logo (without: only once open() or the capture has something) */
	bool logoBeside;       /* ... but only beside the game, on two screens: with one, the
	                        * logo never takes the game's place (the Super Nintendo's default, #208) */
	bool gameFirst;        /* the game on the first screen unless the player chose (FF6-6) */
	bool noticesOnGame;    /* RetroAchievements' notices on the game's screen (FF6-6) */
	bool fitsScreen;       /* drawn to fit: Second screen scale doesn't apply */
	const char* screenKey; /* the setting that says which screen has the game (NULL: "swap") */
	const char* const* settings; /* its rows on This game, NULL-ended */
	bool settingsOwn;      /* ... always saved for this game, whatever the menu's scope (SMW-20, YI-9) */
	const LogoSteps* logo; /* its title screen, for the logo (logo.c) */
	const MapProfile* capture; /* mapcap.c's profile, used while open() said no; its hide
	                            * rectangles (SM-6) */
	const char* scene;     /* what scene_below is, for the log ("the intro") */

	/* ---- a play session (game.c). Any may be NULL.
	 * When each runs:
	 * - core_options: before the core starts (game_run, ahead of the core's
	 *   opening and of open()). The game's code isn't known yet, only its file's
	 *   system: always the system's default's, never a game's own.
	 * - open: once the core has the game (ss_setup). A module without one is on.
	 * - close: as the session ends, whether open() said yes or no. (Neither is
	 *   inherited: they are a module's own.)
	 * - every other hook: only once open() said yes. When it says no, the
	 *   session runs on the system's default's hooks (a Dreamcast game keeps its
	 *   VMU, options and picture), with this module's names and set-up fields.
	 * - logo_picture and the fields: also with no session (the game list, Help,
	 *   Settings for this game, --supported, the logo's thread). */
	bool (*open)(const char* rom, const char* code);
	void (*close)(void);                  /* saves what it keeps beside the save */
	void (*textures)(void);               /* at the start, and after the GPU lost them */
	void (*cheat_codes)(Emu* e);          /* its own codes for the core (YI-18), after the player's cheats, each time those are given to the core */
	void (*before_frame)(uint32_t keys);  /* a snapshot of the game for a hidden copy */
	uint32_t (*keys)(uint32_t keys);      /* the keys the game gets: some taken, a tap's presses added */
	bool (*frozen)(void);                 /* the game stopped: no frames, no sound (SOTN-6) */
	void (*tick)(void);                   /* after the frames: the game's memory read again */
	void (*before_draw)(void);            /* once a drawing: the view's glide */
	bool (*draw)(int s);                  /* the second screen; false: nothing of its own now. It says how many lines its page has
	                                       * (ui_shader_over, or a picture drawn with SHADER_ON), for Look > Shader: ui.h */
	bool (*draw_game)(int s);             /* the game's screen, when it isn't the game's picture (the logo there) */
	void (*draw_over_game)(int s, SDL_Rect img, bool covers); /* over the game's picture; covers: the player hasn't turned them off */
	int (*touch)(const Pointer* p);       /* 0 not its, 1 taken, 2 taken and the view changed */
	bool (*pinch)(void);                  /* two fingers zoom its page now */
	bool (*ahead_hold)(void);             /* #135: no frame runs ahead now */
	bool (*scene_below)(void);            /* #178: the game on the lower screen now */
	void (*state_save)(Blob* b);          /* its blocks in a state's RetroDS part */
	void (*state_load)(const uint8_t* b, size_t n, bool replay);
	void (*setting_changed)(const char* key);
	void (*restart)(void);                /* Restart Game */
	const char* (*run_ahead_note)(void);  /* #135: its note under Run-ahead on the Duo, or NULL */

	/* ---- outside a session: the logo's picture made its own way (RGBA, w x h,
	 * to free; from: where it came from, for the log); NULL: logo's steps */
	uint8_t* (*logo_picture)(const char* rom, int* w, int* h, volatile bool* cancel, const char** from);

	/* ---- a system's default's (a game's own module inherits them) */
	void (*core_options)(void);           /* the player's settings as the core's options: before the core starts (see above), and when one of them changes */
	void (*picture)(int w, int h, int* picW, int* picH); /* the size the core's picture is shown at */
	const char* (*scale)(void);           /* the game screen's scale as drawn (NULL: the setting's) */
} GameModule;
/* (the hooks: open to scale, one after another, nothing between them) */
#define MODULE_HOOKS 25

/* The table, in Help's order: i from 0, NULL past its end. */
const GameModule* module_at(int i);
/* A system's default: the row for its games with no module of their own. */
const GameModule* module_default(SysId sys);
/* The game's own module, or NULL (code: its game code, emu.h; sys NULL: of
 * any system, where only the code is at hand). */
const GameModule* module_own(const System* sys, const char* code);
/* The game's module: its own, else its system's default. NULL without a system. */
const GameModule* module_for(const System* sys, const char* code);
/* The same from a file's path and code (the game list). */
const GameModule* module_for_path(const char* path, const char* code);
/* A session's module, into out: m's names and set-up fields; its hooks (with
 * its base's where it has none), each one it leaves NULL its system's
 * default's (ownHooks), or the
 * default's hooks alone (its open() said no: nothing drawn to fit then, none
 * of its own rows on This game, and the default's logo screen). */
void module_session(GameModule* out, const GameModule* m, bool ownHooks);

/* The rows (each in its game's file; the two plain defaults in modules.c) */
extern const GameModule smModule, alttpModule, alttpRetranslationModule, sotnModule, smwModule, dkcModule, dkc2Module, dkc3Module, mmxModule, yiModule, ff6Module, dcModule;

#endif
