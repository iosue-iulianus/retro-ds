/* Where RetroDS keeps the pictures it makes and fetches, and what it can make
 * again (#271): art/ and cache/ in its folder (asset_dir), beside states/, which
 * is for the save states, what goes with each one, and the settings.
 *
 *   art/<system>/<CODE>/   a game's: disc.jpg or label.jpg (gamepic.h), title.png
 *                          (logo.h; title-r5.png ..., yi-glyphs.png), SteamGridDB's
 *                          hero, logo, thumbs/ and the player's picks, art.cfg
 *                          and look.cfg (sgdb.h)
 *   art/consoles/          the consoles' logos (conlogo.h)
 *   art/clips/             the gallery's pictures of clips, lengths.cfg (gamepage.c)
 *   art/retroachievements/ badges (ra.c)
 *   cache/                 the cores' copies, the ROMs as played, codes.cache...,
 *                          update/ and retrodx/ (downloads)
 *
 * Before 2.1 all of it but the discs' pictures was in states/. folders_init
 * moves it, by renaming: nothing is copied or downloaded again. A file already
 * at the new place wins, and the old one is left. What can't be moved is read
 * where it is, and tried again at the next start. */
#ifndef RETRODS_FOLDERS_H
#define RETRODS_FOLDERS_H

#include "config.h"

#include <stdbool.h>
#include <stddef.h>

/* Once, as RetroDS starts: before anything reads or writes there. */
void folders_init(const Config* cfg);

/* cache/, and cache/<name>: it's there */
const char* cache_dir(void);
void cache_path(const char* name, char* out, size_t n);

/* art/<name>, made if it isn't there */
void art_folder(const char* name, char* out, size_t n);
/* The system a game's code is for, as art/'s folders are called */
const char* art_system(const char* code);
/* art/<system>/<CODE> (made or not) */
void art_game_dir(const char* code, char* out, size_t n);

/* Each of these: where it is now, or where it was when that one couldn't be moved */
/* the folder of a game's SteamGridDB art and picks, all of it in one place */
void art_sgdb_dir(const char* code, char* out, size_t n);
/* one of a game's own pictures: "title.png", "title-r5.png", "yi-glyphs.png" */
void art_title(const char* code, const char* name, char* out, size_t n);
/* a badge's file */
void art_badge(const char* file, char* out, size_t n);
/* a clip's picture (the clip's file name and .png); its line in lengths.cfg, false: none */
void art_clip(const char* file, char* out, size_t n);
bool art_clip_length(const char* clip, char* out, size_t n);

#endif
