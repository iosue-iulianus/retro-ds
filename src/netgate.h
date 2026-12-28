/* One gate over everything RetroDS itself does on the network (#268): updates,
 * art, achievements, the VMU Pro's sync. While it's held nothing new starts (a
 * request waits, on its own thread) and what was already going finishes. The
 * microphone (mic.c) opens only while it's held and quiet: the owner's rule, no
 * network traffic whatsoever while it's open.
 * Every request goes through net_begin and net_end (tools/mic_check.py). */
#ifndef RETRODS_NETGATE_H
#define RETRODS_NETGATE_H

#include <stdbool.h>

/* Round a request, on the thread that makes it; one inside another counts once.
 * Waits while the gate is held. False: not now, and no net_end (only on the
 * thread that holds it, which can't wait for itself). */
bool net_begin(void);
void net_end(void);

/* Nothing new starts from now on. From one thread, which lets go of it too. */
void net_hold(void);
/* held, and nothing is going any more */
bool net_quiet(void);
void net_release(void);

#endif
