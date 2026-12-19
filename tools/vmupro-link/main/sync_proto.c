/* The VMU Pro side of RetroDS's card sync: sync_proto.h says what and why.
 *
 * Only what the VMU Pro's firmware exports is called here (fopen, fread,
 * fwrite, fclose, malloc, memcmp, memcpy, strlen, send, recv): an app
 * asking for anything else doesn't load (findings.md, Dec 19, 2026: the
 * probes). No snprintf: paths are put together by hand. */
#include "sync_proto.h"

#include <stdio.h>
#include <string.h>

#include <sys/socket.h>

static bool send_all(int sock, const void* data, size_t n) {
	const uint8_t* p = data;
	while (n) {
		int k = send(sock, p, n, 0);
		if (k <= 0) return false;
		p += k, n -= (size_t) k;
	}
	return true;
}

static bool recv_all(int sock, void* data, size_t n) {
	uint8_t* p = data;
	while (n) {
		int k = recv(sock, p, n, 0);
		if (k <= 0) return false;
		p += k, n -= (size_t) k;
	}
	return true;
}

static void put32(uint8_t* p, uint32_t v) {
	p[0] = (uint8_t) v, p[1] = (uint8_t) (v >> 8), p[2] = (uint8_t) (v >> 16), p[3] = (uint8_t) (v >> 24);
}
static uint32_t get32(const uint8_t* p) {
	return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}

static bool reply(int sock, char what, const void* data, uint32_t n) {
	uint8_t head[5] = { (uint8_t) what };
	put32(head + 1, n);
	return send_all(sock, head, 5) && (!n || send_all(sock, data, n));
}

/* text onto the end of out (k: its length so far); false when it won't fit */
static bool append(char* out, size_t size, size_t* k, const char* text, size_t n) {
	if (*k + n + 1 > size) return false;
	memcpy(out + *k, text, n);
	*k += n;
	out[*k] = 0;
	return true;
}

bool sync_card_path(const SyncHost* host, const uint8_t* msg, uint32_t n, char* path, size_t size,
                    char* folder, size_t folder_size, uint32_t* at) {
	if (n < 1) return false;
	uint32_t len = msg[0];
	if (len < 1 || len > 15 || n < len + 2) return false;
	const char* id = (const char*) msg + 1;
	for (uint32_t i = 0; i < len; ++i)
		if (!((id[i] >= 'A' && id[i] <= 'Z') || (id[i] >= '0' && id[i] <= '9'))) return false;
	unsigned channel = msg[1 + len];
	if (channel < 1 || channel > 99) return false;
	char num[3];
	size_t num_n = 0;
	if (channel >= 10) num[num_n++] = (char) ('0' + channel / 10);
	num[num_n++] = (char) ('0' + channel % 10);

	size_t k = 0;
	if (!append(folder, folder_size, &k, host->root, strlen(host->root)) || !append(folder, folder_size, &k, "/Dreamcast/", 11)
	    || !append(folder, folder_size, &k, id, len))
		return false;
	k = 0;
	if (!append(path, size, &k, folder, strlen(folder)) || !append(path, size, &k, "/", 1) || !append(path, size, &k, id, len)
	    || !append(path, size, &k, "-", 1) || !append(path, size, &k, num, num_n) || !append(path, size, &k, ".vmu", 4))
		return false;
	*at = len + 2;
	return true;
}

static void said(const SyncHost* host, const char* what) {
	if (host->said) host->said(what);
}

/* a VMU card: its root block starts with sixteen 0x55 bytes */
static bool is_card(const uint8_t* data) {
	for (int i = 0; i < 16; ++i)
		if (data[255 * 512 + i] != 0x55) return false;
	return true;
}

static uint32_t put_card(const SyncHost* host, const char* path, const char* folder, const uint8_t* data, uint8_t* back) {
	if (!is_card(data)) return SYNC_PUT_REFUSED;
	char dreamcast[200];
	size_t k = 0;
	if (append(dreamcast, sizeof(dreamcast), &k, host->root, strlen(host->root)) && append(dreamcast, sizeof(dreamcast), &k, "/Dreamcast", 10))
		host->make_folder(dreamcast);
	host->make_folder(folder);
	FILE* f = fopen(path, "wb");
	if (!f) return SYNC_PUT_FAILED;
	size_t wrote = fwrite(data, 1, SYNC_CARD_BYTES, f);
	if (fclose(f) != 0 || wrote != SYNC_CARD_BYTES) return SYNC_PUT_FAILED;
	f = fopen(path, "rb");
	if (!f) return SYNC_PUT_DIFFERS;
	size_t got = fread(back, 1, SYNC_CARD_BYTES, f);
	fclose(f);
	return got == SYNC_CARD_BYTES && !memcmp(back, data, SYNC_CARD_BYTES) ? SYNC_PUT_OK : SYNC_PUT_DIFFERS;
}

void sync_serve(int sock, const SyncHost* host, uint8_t* buf, uint8_t* card) {
	for (;;) {
		uint8_t head[5];
		if (!recv_all(sock, head, 5)) {
			said(host, "the link dropped");
			return;
		}
		uint32_t n = get32(head + 1);
		if (n > SYNC_MSG_MAX || (n && !recv_all(sock, buf, n))) {
			said(host, "a message it couldn't read");
			return;
		}
		char path[200], folder[160];
		uint32_t at = 0;
		uint8_t out[4];
		bool on = true;
		switch (head[0]) {
		case 'H':
			on = reply(sock, 'h', SYNC_HELLO " (VMU Pro)", sizeof(SYNC_HELLO " (VMU Pro)") - 1);
			break;
		case 'S': {
			uint32_t size = 0xFFFFFFFFu;
			if (sync_card_path(host, buf, n, path, sizeof(path), folder, sizeof(folder), &at) && host->exists(path))
				size = (uint32_t) host->size(path);
			put32(out, size);
			on = reply(sock, 's', out, 4);
			break;
		}
		case 'G': {
			uint32_t size = 0;
			FILE* f = sync_card_path(host, buf, n, path, sizeof(path), folder, sizeof(folder), &at) && host->exists(path) ? fopen(path, "rb") : NULL;
			if (f) {
				size = (uint32_t) fread(card, 1, SYNC_CARD_BYTES, f);
				fclose(f);
				said(host, "sent a card");
			}
			on = reply(sock, 'g', card, size);
			break;
		}
		case 'P': {
			uint32_t result = SYNC_PUT_REFUSED;
			if (sync_card_path(host, buf, n, path, sizeof(path), folder, sizeof(folder), &at) && n - at == SYNC_CARD_BYTES)
				result = put_card(host, path, folder, buf + at, card);
			said(host, result == SYNC_PUT_OK ? "took a card" : result == SYNC_PUT_REFUSED ? "refused a card" : "a card couldn't be written");
			put32(out, result);
			on = reply(sock, 'p', out, 4);
			break;
		}
		case 'B':
			reply(sock, 'b', NULL, 0);
			said(host, "done");
			return;
		default:
			on = reply(sock, '?', NULL, 0);
			break;
		}
		if (!on) {
			said(host, "the link dropped");
			return;
		}
		if (host->stop && host->stop()) return;
	}
}
