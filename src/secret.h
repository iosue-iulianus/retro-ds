/* Secrets RetroDS keeps for the player (#90): RetroAchievements' sign-in
 * token and SteamGridDB's API key, each a few lines of text.
 *
 * Android: encrypted (AES-GCM) with a key held in Android's Keystore, which
 * never leaves it, and kept in the app's own no-backup folder: no other app
 * can read it, it isn't backed up, and a copy taken off the device can't be
 * decrypted. Not in the RetroDS folder, which any app with All files access
 * can read. A file kept there by an older RetroDS (`path`) is moved in the
 * first time and deleted.
 *
 * Elsewhere (the desktop): the file at `path`, readable by its owner only
 * (0600), written whole or not at all.
 *
 * Never logged: the log says only that a secret was kept, forgotten or
 * couldn't be. */
#ifndef RETRODS_SECRET_H
#define RETRODS_SECRET_H

#include <stdbool.h>
#include <stddef.h>

/* the secret called name (letters, digits and '-') into out; false if
 * there's none (out empty) */
bool secret_read(const char* name, const char* path, char* out, size_t n);
/* keeps text as the secret called name ("" forgets it); false if it
 * couldn't be kept */
bool secret_write(const char* name, const char* path, const char* text);

#endif
