/* RetroDS's side of the link to a VMU Pro (issue #175): connect to the
 * RetroDS app on it, read and write whole cards. The messages and the app:
 * tools/vmupro-link/main/sync_proto.h. Its tests: tools/test_vmu.c (make
 * test-vmu), against the app's own code on the PC.
 *
 * RetroDS connects; the app listens (the VMU Pro's firmware lets an app
 * accept a connection but not broadcast: findings.md, Dec 19, 2026). It is
 * found by trying the addresses of the Duo's own network on the app's port,
 * or at an address the player typed. Everything here blocks, for at most
 * its timeout: call it off the frame's thread. */
#ifndef RETRODS_VMUPRO_H
#define RETRODS_VMUPRO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define VMUPRO_PORT 37420
#define VMUPRO_CARD_BYTES 131072

typedef struct {
	int sock;            /* -1: not connected */
	char who[64];        /* its hello ("retrods-sync 1 (VMU Pro)") */
	char error[96];      /* what went wrong last, for the player and the log */
} VmuPro;

/* Connect to the app at host ("192.168.0.53") and port, and check it's
 * RetroDS's app. timeout_ms bounds the connection and each answer after. */
bool vmupro_connect(VmuPro* v, const char* host, int port, int timeout_ms);

/* Find the app on this device's own network (its /24: the 254 addresses
 * beside this one), all at once, waiting timeout_ms. found: its address. */
bool vmupro_find(int port, int timeout_ms, char* found, size_t size);

/* A card's size on the VMU Pro: 131,072, or 0 if it isn't there; -1 if the
 * link failed (v->error says). id is the VMU Pro's ("MK51117"). */
long vmupro_card_size(VmuPro* v, const char* id, int channel);

/* Read a card whole into data (VMUPRO_CARD_BYTES). False if it isn't
 * there (v->error empty) or the link failed (v->error says). */
bool vmupro_card_get(VmuPro* v, const char* id, int channel, uint8_t* data);

/* Write a card whole; true only once the app has read it back the same. */
bool vmupro_card_put(VmuPro* v, const char* id, int channel, const uint8_t* data);

/* Say goodbye and close. */
void vmupro_close(VmuPro* v);

#endif
