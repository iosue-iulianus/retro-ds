/* Title-screen logos pulled out of the game itself (no image files needed).
 *
 * The ROM is booted in a silent emulator core and run to its title screen;
 * the part of the picture its module names (its logo's steps, modules.h) is
 * cached as a PNG, so this
 * only happens once per game. */
#ifndef RETRODS_LOGO_H
#define RETRODS_LOGO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Synchronous extraction. Returns false if the game's module names no logo
 * or the logo couldn't be found. */
bool logo_extract(const char* romPath, const char* gameCode, const char* outPng);

/* Nothing to see in an RGBA picture: all of it clear, or what's left one
 * colour (the title didn't come up). */
bool logo_blank(const uint8_t* rgba, int w, int h);

/* Background queue: extracts outPng if it doesn't exist yet. */
void logo_request(const char* romPath, const char* gameCode, const char* outPng);
/* Changes every time a queued logo finishes; compare to know when to reload. */
uint32_t logo_generation(void);
/* Background work done / total (queued + running + done) since the queue was
 * last idle; done == total when there's nothing left to do. */
void logo_progress(int* done, int* total);
/* A game's jobs (its logo) to the front of the queue, in
 * the order of the calls' reverse (the last call's first); urgent: they run
 * even while the queue's paused (the game about to start). */
void logo_front(const char* gameCode, bool urgent);
/* A job for this game queued or running; NULL: any job running. */
bool logo_busy(const char* gameCode);
/* While a game's played: only urgent jobs run (the game's own, asked for
 * while paused), the rest wait for the game list. */
void logo_pause(bool on);
void logo_shutdown(void);

/* The path of a logo's second picture (its steps' drop) */
void logo_drop_path(const char* logoPng, char* out, size_t n);

#endif
