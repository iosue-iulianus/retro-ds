/* SteamGridDB (issue #37): hero art and logos for the game list, from
 * steamgriddb.com's API with the player's own key (none ships: the repo is
 * public). Off by default. Everything that touches the network runs on a
 * worker thread of its own, and pictures are decoded on another: the game
 * list never waits for either. What's been downloaded is kept in
 * <state_dir>/steamgriddb/<CODE>/ (hero.png, logo.png and art.cfg: the
 * SteamGridDB game and pictures chosen), so a game's art shows offline once
 * it's been fetched. The key is kept in <state_dir>/steamgriddb/key.cfg,
 * readable by the app only, and never logged. */
#ifndef RETRODS_SGDB_H
#define RETRODS_SGDB_H

#include "config.h"

#include <SDL.h>
#include <stdbool.h>
#include <stddef.h>

/* Where things are kept, and the key (steamgriddb_key, else key.cfg).
 * Call again when the settings change. */
void sgdb_init(const Config* cfg);
/* On (steamgriddb = 1) with a key. */
bool sgdb_active(const Config* cfg);
/* A key in retrods.cfg (steamgriddb_key) moved into RetroDS's own storage
 * (secret.h: encrypted on Android) and taken out of the file, as if entered
 * in Settings (#90). Before sgdb_init; the command line's stays as it is. */
void sgdb_take_config_key(Config* cfg);
bool sgdb_has_key(void);
/* The key comes from retrods.cfg (steamgriddb_key), not from Settings. */
bool sgdb_key_from_config(void);
/* Keeps the key entered in Settings ("": forgets it). False if it isn't
 * one (letters and digits only). */
bool sgdb_set_key(const char* key);
/* Bumped whenever something finishes (art saved, a list or search
 * answered, a picture decoded): draw again. */
unsigned sgdb_generation(void);
/* The last problem, for the player ("" none): a key refused, no answer. */
void sgdb_problem(char* out, size_t n);
/* the problem when the key is refused: nothing to try again until it changes */
#define SGDB_KEY_REFUSED "SteamGridDB didn't accept the API key: check it in Settings > Integrations."

/* The name to search SteamGridDB for: the profile's title when the game
 * has one, else its name in the list with region tags left out and a
 * trailing ", The" put in front; "Final Fantasy II / III" on the Super
 * Nintendo are IV and VI. */
void sgdb_query_name(const char* listName, const char* profileTitle, bool snes, char* out, size_t n);

/* The game's art on disk (false: none yet). */
bool sgdb_hero_file(const char* code, char* out, size_t n);
bool sgdb_logo_file(const char* code, char* out, size_t n);
/* Asks for the game's art if it's never been looked up: the search for
 * query, the first matching game, its first hero and its first official
 * logo. The newest ask goes first. */
void sgdb_want(const char* code, const char* query);

/* Pictures decoded on the loader thread: ask, then take (NULL: not yet, or
 * it couldn't be read: sgdb_failed). The surface is RGBA32 and the
 * caller's, made no bigger than maxW x maxH (0: no limit) keeping its
 * shape. A request is the file at that size: two callers asking for the
 * same file at different sizes (the top screen's hero and its tile) each
 * get theirs; taking one that's gone (its slot given to another) asks for
 * it again. */
void sgdb_load(const char* path, int maxW, int maxH);
SDL_Surface* sgdb_take(const char* path, int maxW, int maxH);
bool sgdb_failed(const char* path, int maxW, int maxH);

/* ---- the picker (Y on the game list) */
enum { SGDB_HEROES, SGDB_LOGOS, SGDB_KINDS };
enum { SGDB_IDLE, SGDB_BUSY, SGDB_READY, SGDB_FAILED };
typedef struct {
	int id, w, h;
	char style[16];
	char author[48];
	char thumb[1100]; /* its thumbnail on disk ("" until downloaded) */
} SgdbArt;
typedef struct {
	int id;
	int year; /* 0: unknown */
	bool verified;
	char name[128];
} SgdbGame;
/* The SteamGridDB game matched to this one: false if none (yet). */
bool sgdb_game_of(const char* code, int* id, char* name, size_t n);
/* The picture chosen for it: its SteamGridDB id, 0 none found, -1 the
 * player chose none (no hero / the usual logo). */
int sgdb_chosen(const char* code, int kind);
/* Lists the matched game's heroes or logos, their thumbnails downloaded
 * one by one; get copies up to max of them, *state an SGDB_ state. */
void sgdb_list(const char* code, int kind);
int sgdb_list_get(int kind, SgdbArt* out, int max, int* state);
/* The picker closed: stop fetching thumbnails, forget the lists. */
void sgdb_list_close(void);
/* A search of SteamGridDB's games (the custom search). */
void sgdb_search(const char* term);
int sgdb_search_get(SgdbGame* out, int max, int* state);
/* Match the game to another SteamGridDB game: its first hero and logo
 * are fetched as for a new game. */
void sgdb_set_game(const char* code, int gameId, const char* name);
/* Use this hero or logo (downloaded on the worker); id -1: none. */
void sgdb_choose(const char* code, int kind, int id);
/* A choice is being downloaded for this game. */
bool sgdb_busy(const char* code);
/* What the worker is doing for this game, in the player's words ("Downloading
 * the hero: 1.4 MB (3 s)"): false if nothing. */
bool sgdb_progress(const char* code, char* out, size_t n);

/* ---- a game's own look over the art (the picker's Layout tab): these
 * settings, kept in <CODE>/look.cfg; what it doesn't set is as in Settings */
#define SGDB_LOOK_KEYS 6
extern const char* const sgdbLookKeys[SGDB_LOOK_KEYS];
/* the game's own value for key (false: it has none) */
bool sgdb_look_get(const char* code, const char* key, char* out, size_t n);
/* value "": as in Settings */
void sgdb_look_set(const char* code, const char* key, const char* value);

/* ---- the picker's screen (sgdb_ui.c), over the game list's touch screen;
 * cfg: the settings (the Layout tab's "As in Settings") */
void sgdb_picker_open(const Config* cfg, const char* code, const char* gameName, const char* query);
bool sgdb_picker_is_open(void);
/* its tab and the item chosen there (menu haptics, #109); false: it isn't open */
bool sgdb_picker_where(int* tab, int* item);
/* what's chosen there is a setting A steps (its Layout tab), not a choice A makes: the hint pill's word (#107) */
bool sgdb_picker_on_setting(void);
/* a frame's input: false once it's closed */
bool sgdb_picker_input(int touchScreen);
void sgdb_picker_draw(int touchScreen);
/* its pictures let go (a renderer reset): made again when next drawn */
void sgdb_picker_textures_free(void);

#endif
