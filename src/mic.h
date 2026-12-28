/* The microphone (#268, blow on the cartridge): the only file that may open
 * one. The owner's rules (Dec 28, 2026), which nobody loosens without the owner
 * (docs/MENUS.md, Blow on the cartridge; tools/mic_check.py):
 *
 *   No saved recordings whatsoever on the device
 *   Recording cleared out of memory when finished
 *   mics are disabled any other time in the app - no exceptions
 *   No network traffic whatsoever
 *
 * 50 ms of sound at a time, in one buffer, written over each time and zeroed
 * before the microphone closes. Whether it's a blow, and how strong, is all
 * that leaves mic.c: keep both in memory, never in a file or the log. */
#ifndef RETRODS_MIC_H
#define RETRODS_MIC_H

#include <stdbool.h>
#include <stdint.h>

/* this device may have one RetroDS can use (Android only) */
bool mic_there(void);
/* the player has allowed it already */
bool mic_allowed(void);
/* Android's own question, answered later: mic_answer says 0 while it's up, 1 yes, -1 no */
void mic_ask(void);
int mic_answer(void);

/* Opens it and listens for one blow, on a thread. False, and nothing opened: it
 * isn't allowed, or the network isn't held and quiet (netgate.h). */
bool mic_open(void);
/* it may still be open: true until it's closed and the sound is zeroed */
bool mic_on(void);
/* a blow was heard: it closes by itself then, as it does after 17 s or an error */
bool mic_blown(void);
/* how strong what it hears now, or the blow, is: 0 to 1, 0 for what isn't like a blow */
float mic_strength(void);
/* RetroDS is in front, or not (Android says, on its own thread): not, and it
 * closes, and doesn't open until it's back */
void mic_front(bool front);
/* close it: at once back, or once it's closed */
void mic_close(void);
void mic_close_now(void);

#ifndef __ANDROID__
/* The desktop build has no microphone: a test's stand-in, given its sound (16,000
 * a second, one channel) by the caller as the time goes by. */
void mic_test(bool there, bool allowed, bool says_yes);
void mic_test_hear(const int16_t* sound, int n);
#endif

#endif
