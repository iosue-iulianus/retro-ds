/* RetroDS's own sounds: RetroAchievements' unlock sounds (Look and Feel's
 * Unlock sound: Green or Blue, each a common unlock and a rare one, under
 * 10% of players), embedded by tools/embed_sounds.py from assets/sounds/. In
 * a game they're mixed into its sound (48 kHz stereo, before the volume);
 * outside one (Settings, stepping the row) they play on a device of their
 * own. */
#ifndef RETRODS_SOUND_H
#define RETRODS_SOUND_H

#include <stdbool.h>
#include <stdint.h>

enum { SND_GREEN_COMMON, SND_GREEN_RARE, SND_BLUE_COMMON, SND_BLUE_RARE, SND_COUNT };

/* the sound for an unlock in Unlock sound's set ("green", "blue"; "off" or
 * anything else: -1), the rare one when rare */
int sound_for(const char* set, bool rare);
/* starts it in the game's sound (one at a time: a new one replaces it) */
void sound_play(int id);
/* adds what's playing into frames of 48 kHz stereo sound */
void sound_mix(int16_t* buf, int frames);
/* outside a game: first, then (if >= 0) second, on a device of their own */
void sound_preview(int first, int second);
/* that device closed: done playing (sound_preview_idle), or a game's sound starting */
void sound_preview_idle(void);
void sound_preview_stop(void);
/* outside a game: a plain beep, a square wave at hz for ms, made here (no
 * recording): the VMU's power-on beep, as a Dreamcast game starts (#171) */
void sound_beep(int hz, int ms);

#endif
