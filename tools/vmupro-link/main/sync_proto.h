/* The VMU Pro side of RetroDS's card sync (issue #175): what the app on
 * the VMU Pro (sync.c) answers when RetroDS connects to it. Shared with the
 * PC's tests (tools/test_vmu.c builds it with POSIX's files and sockets),
 * so the code tested is the code the VMU Pro runs. RetroDS's side:
 * src/vmupro.c.
 *
 * A message, both ways: 1 byte what, 4 bytes length (low byte first), then
 * that many bytes. RetroDS asks, the app answers:
 *
 *   'H'                          -> 'h' "retrods-sync 1 ..." (who it is)
 *   'S' card                     -> 's' 4 bytes: the card's size, 0xFFFFFFFF if it isn't there
 *   'G' card                     -> 'g' the card's bytes (none if it isn't there)
 *   'P' card, then 131,072 bytes -> 'p' 4 bytes: SYNC_PUT_*
 *   'B'                          -> 'b' (goodbye: the app waits for the next connection)
 *
 * A card is named by the game's VMU Pro id and a channel: a byte, the id's
 * length, the id (capital letters and digits, at most 15), then a byte,
 * the channel (1 to 99). It is the file /sdcard/Dreamcast/<id>/<id>-<channel>.vmu:
 * the app reads and writes nothing else.
 *
 * The firmware gives an app no rename, no delete and no file dates
 * (findings.md, Dec 19, 2026), so a card is written in place, whole, then
 * read back and compared; RetroDS backs up what it replaces before it asks. */
#ifndef RETRODS_SYNC_PROTO_H
#define RETRODS_SYNC_PROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SYNC_PORT 37420
#define SYNC_HELLO "retrods-sync 1"
#define SYNC_CARD_BYTES 131072
#define SYNC_MSG_MAX (SYNC_CARD_BYTES + 64)

enum {
	SYNC_PUT_OK = 0,        /* written, and read back the same */
	SYNC_PUT_REFUSED = 1,   /* not a card's name, not 131,072 bytes, or not a VMU card (no root block) */
	SYNC_PUT_FAILED = 2,    /* it couldn't be written */
	SYNC_PUT_DIFFERS = 3,   /* written, but read back it differs: the card may be damaged */
};

/* What the side it runs on gives it: on the VMU Pro the firmware's
 * functions, on the PC POSIX's. */
typedef struct {
	const char* root;                          /* "/sdcard" on the VMU Pro */
	bool (*exists)(const char* path);
	long (*size)(const char* path);
	void (*make_folder)(const char* path);
	void (*said)(const char* what);            /* a line for the app's screen and log (may be NULL) */
	bool (*stop)(void);                        /* checked between messages: the player left (may be NULL) */
} SyncHost;

/* Answer RetroDS on a connected socket until it says goodbye, the link
 * drops or host->stop says so. buf holds SYNC_MSG_MAX bytes, card
 * SYNC_CARD_BYTES (for reading a written card back). */
void sync_serve(int sock, const SyncHost* host, uint8_t* buf, uint8_t* card);

/* A card's path from its name in a message (the id's length, the id, the
 * channel): false if it isn't a card's name. at: the bytes it took. */
bool sync_card_path(const SyncHost* host, const uint8_t* msg, uint32_t n, char* path, size_t size,
                    char* folder, size_t folder_size, uint32_t* at);

#endif
