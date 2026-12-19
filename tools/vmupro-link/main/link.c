/* RetroDS Link test: an app for the 8BitMods VMU Pro, for issue #171's
 * questions about it (a throwaway test, not part of RetroDS, never shipped).
 *
 * It connects over Wi-Fi to tools/vmupro-link/server.py on a PC and does
 * what the server asks: answer a ping, say whether a file is there, send a
 * file (a game's card, /sdcard/Dreamcast/<ID>/<ID>-1.vmu), take one (only
 * into /sdcard/Dreamcast/RDSTEST/: never over a save of the owner's), and
 * draw a VMU picture (48 x 32) on its screen. The server measures the rest:
 * how long a card takes, how late a picture arrives, whether the app keeps
 * answering while the VMU Pro is docked.
 *
 * The server's address comes from /sdcard/retrods-link.txt: "192.168.0.2
 * 37400" (address, port). Wi-Fi is joined in the VMU Pro's own settings.
 *
 * Only functions the SDK's own examples and pages use are called here
 * (the firmware's loader gives an app its functions, and one it doesn't
 * have stops the app loading): probe.c tries the others one by one.
 *
 * A message, both ways: 1 byte what, 4 bytes length (low byte first), then
 * that many bytes. */
#include "vmupro_sdk.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>

static const char* TAG = "[RetroDSLink]";

#define CONFIG "/sdcard/retrods-link.txt"
#define TEST_DIR "/sdcard/Dreamcast/RDSTEST"
#define VMU_W 48
#define VMU_H 32
#define MSG_MAX (160 * 1024) /* a card is 131,072 bytes */

static char host[64] = "";
static char port[8] = "37400";
static char line1[48] = "Press A to connect";
static char line2[48] = "";
static char line3[48] = "";
static unsigned long nMsgs, nPictures, nBytesIn, nBytesOut;
static uint8_t lcd[VMU_W * VMU_H / 8];
static bool haveLcd;

static void draw(void) {
	vmupro_display_clear(haveLcd ? VMUPRO_COLOR_VMUGREEN : VMUPRO_COLOR_BLACK);
	if (haveLcd) {
		/* the VMU's picture, each pixel 5 x 5: the whole 240 across */
		const int s = 5, top = 40;
		for (int y = 0; y < VMU_H; ++y) {
			for (int x = 0; x < VMU_W;) {
				if (!(lcd[y * 6 + x / 8] & (0x80 >> (x & 7)))) {
					++x;
					continue;
				}
				int x1 = x;
				while (x1 < VMU_W && (lcd[y * 6 + x1 / 8] & (0x80 >> (x1 & 7)))) ++x1;
				vmupro_draw_fill_rect(x * s, top + y * s, x1 * s - 1, top + y * s + s - 1, VMUPRO_COLOR_VMUINK);
				x = x1;
			}
		}
	} else {
		vmupro_set_font(VMUPRO_FONT_MEDIUM);
		vmupro_draw_text("RetroDS Link test", 8, 8, VMUPRO_COLOR_ORANGE, VMUPRO_COLOR_BLACK);
		vmupro_set_font(VMUPRO_FONT_SMALL);
		vmupro_draw_text(host[0] ? host : "no " CONFIG, 8, 40, VMUPRO_COLOR_GREY, VMUPRO_COLOR_BLACK);
		vmupro_draw_text(line1, 8, 70, VMUPRO_COLOR_WHITE, VMUPRO_COLOR_BLACK);
		vmupro_draw_text(line2, 8, 90, VMUPRO_COLOR_WHITE, VMUPRO_COLOR_BLACK);
		vmupro_draw_text(line3, 8, 110, VMUPRO_COLOR_GREY, VMUPRO_COLOR_BLACK);
		char counts[48];
		vmupro_snprintf(counts, sizeof(counts), "%lu msgs, %lu K in, %lu K out", nMsgs, nBytesIn / 1024, nBytesOut / 1024);
		vmupro_draw_text(counts, 8, 150, VMUPRO_COLOR_GREY, VMUPRO_COLOR_BLACK);
		vmupro_draw_text("A: connect  hold B: exit", 8, 220, VMUPRO_COLOR_GREY, VMUPRO_COLOR_BLACK);
	}
	vmupro_push_double_buffer_frame();
}

static void read_config(void) {
	FILE* f = fopen(CONFIG, "rb");
	if (!f) return;
	char text[96];
	size_t n = fread(text, 1, sizeof(text) - 1, f);
	fclose(f);
	text[n] = 0;
	size_t i = 0, k = 0;
	while (text[i] == ' ' || text[i] == '\r' || text[i] == '\n') ++i;
	while (text[i] && text[i] != ' ' && text[i] != '\r' && text[i] != '\n' && k + 1 < sizeof(host)) host[k++] = text[i++];
	host[k] = 0;
	while (text[i] == ' ') ++i;
	k = 0;
	while (text[i] >= '0' && text[i] <= '9' && k + 1 < sizeof(port)) port[k++] = text[i++];
	if (k) port[k] = 0;
}

static bool send_all(int sock, const void* data, size_t n) {
	const uint8_t* p = data;
	while (n) {
		int k = send(sock, p, n, 0);
		if (k <= 0) return false;
		p += k, n -= (size_t) k, nBytesOut += (unsigned long) k;
	}
	return true;
}

static bool recv_all(int sock, void* data, size_t n) {
	uint8_t* p = data;
	while (n) {
		int k = recv(sock, p, n, 0);
		if (k <= 0) return false;
		p += k, n -= (size_t) k, nBytesIn += (unsigned long) k;
	}
	return true;
}

static void put32(uint8_t* p, uint32_t v) {
	p[0] = (uint8_t) v, p[1] = (uint8_t) (v >> 8), p[2] = (uint8_t) (v >> 16), p[3] = (uint8_t) (v >> 24);
}
static void put64(uint8_t* p, uint64_t v) {
	put32(p, (uint32_t) v), put32(p + 4, (uint32_t) (v >> 32));
}
static uint32_t get32(const uint8_t* p) {
	return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}

static bool reply(int sock, char what, const void* data, uint32_t n) {
	uint8_t head[5] = { (uint8_t) what };
	put32(head + 1, n);
	return send_all(sock, head, 5) && (!n || send_all(sock, data, n));
}

/* the path in a message: its first byte the length, then the path */
static bool msg_path(const uint8_t* msg, uint32_t n, char* path, size_t pathN, uint32_t* after) {
	if (n < 1 || msg[0] == 0 || (uint32_t) msg[0] + 1 > n || (size_t) msg[0] + 1 > pathN) return false;
	memcpy(path, msg + 1, msg[0]);
	path[msg[0]] = 0;
	*after = (uint32_t) msg[0] + 1;
	return true;
}

/* The buttons by vmupro_btn_held only. On firmware 2.1.1 vmupro_btn_pressed
 * didn't see B (an app couldn't be left; B started A's action instead),
 * while held read it right (Dec 19, 2026, #171): presses are worked out
 * here from held, B is held half a second to leave, and which buttons are
 * held is logged whenever it changes (to learn the firmware's numbering;
 * A and B held together is the firmware's own way out). */
static uint32_t heldNow, heldWas;
static int bFrames;
static void buttons_read(void) {
	vmupro_btn_read();
	heldWas = heldNow, heldNow = 0;
	for (int b = DPad_Up; b <= Btn_Bottom; ++b)
		if (vmupro_btn_held((vmupro_btn_t) b)) heldNow |= 1u << b;
	if (heldNow != heldWas) vmupro_log(VMUPRO_LOG_INFO, TAG, "buttons held: 0x%03lx", (unsigned long) heldNow);
	bFrames = heldNow & (1u << Btn_B) ? bFrames + 1 : 0;
}
static bool button_down(vmupro_btn_t b) { /* held now, not at the last read */
	return (heldNow & (1u << b)) && !(heldWas & (1u << b));
}
static bool want_exit(void) { /* B held half a second (frames of about 16 ms) */
	return bFrames >= 30;
}

/* everything the server asks, until it says goodbye or the link drops */
static void serve(int sock) {
	uint8_t* msg = malloc(MSG_MAX);
	if (!msg) {
		vmupro_snprintf(line2, sizeof(line2), "no memory for a card");
		return;
	}
	bool on = true;
	while (on) {
		uint8_t head[5];
		if (!recv_all(sock, head, 5)) {
			vmupro_snprintf(line2, sizeof(line2), "link dropped (errno %d)", errno);
			break;
		}
		uint32_t n = get32(head + 1);
		if (n > MSG_MAX || (n && !recv_all(sock, msg, n))) {
			vmupro_snprintf(line2, sizeof(line2), "bad message %c, %lu bytes", head[0], (unsigned long) n);
			break;
		}
		++nMsgs;
		char path[200];
		uint32_t at = 0;
		switch (head[0]) {
		case 'H': { /* hello: who this is */
			static const char hello[] = "retrods-link 0.1 (VMU Pro C SDK 2.0.0)";
			on = reply(sock, 'h', hello, sizeof(hello) - 1);
			break;
		}
		case 'E': { /* a ping: its bytes back, with this side's clock (microseconds since it started) */
			uint8_t out[8 + 64];
			uint32_t k = n > 64 ? 64 : n;
			put64(out, vmupro_get_time_us());
			memcpy(out + 8, msg, k);
			on = reply(sock, 'e', out, 8 + k);
			break;
		}
		case 'S': { /* is this file there: its size, or 0xFFFFFFFF */
			uint8_t out[4];
			uint32_t size = 0xFFFFFFFFu;
			if (msg_path(msg, n, path, sizeof(path), &at) && vmupro_file_exists(path)) size = (uint32_t) vmupro_get_file_size(path);
			put32(out, size);
			on = reply(sock, 's', out, 4);
			break;
		}
		case 'G': { /* send this file (nothing: it can't be read) */
			uint32_t size = 0;
			FILE* f = msg_path(msg, n, path, sizeof(path), &at) ? fopen(path, "rb") : NULL;
			if (f) {
				size = (uint32_t) fread(msg, 1, MSG_MAX, f);
				fclose(f);
			}
			vmupro_snprintf(line3, sizeof(line3), "sent %lu bytes", (unsigned long) size);
			on = reply(sock, 'g', msg, size);
			break;
		}
		case 'P': { /* take this file: only into the test folder */
			uint8_t out[4] = { 0 };
			if (msg_path(msg, n, path, sizeof(path), &at) && strlen(path) > sizeof(TEST_DIR) && !memcmp(path, TEST_DIR "/", sizeof(TEST_DIR)) && !strstr(path, "..")) {
				vmupro_create_folder(TEST_DIR);
				FILE* f = fopen(path, "wb");
				if (f) {
					put32(out, (uint32_t) fwrite(msg + at, 1, n - at, f));
					fclose(f);
				}
				vmupro_snprintf(line3, sizeof(line3), "took %lu bytes", (unsigned long) get32(out));
			} else {
				vmupro_snprintf(line3, sizeof(line3), "refused a file outside the test folder");
			}
			on = reply(sock, 'p', out, 4);
			break;
		}
		case 'L': { /* a VMU picture: an 8-byte mark, then 192 bytes (6 a row, the top row first, the high bit the left pixel) */
			if (n == 8 + sizeof(lcd)) {
				uint8_t out[24];
				memcpy(out, msg, 8);
				put64(out + 8, vmupro_get_time_us());
				memcpy(lcd, msg + 8, sizeof(lcd));
				haveLcd = true;
				++nPictures;
				draw();
				put64(out + 16, vmupro_get_time_us());
				on = reply(sock, 'l', out, sizeof(out));
			} else {
				on = reply(sock, 'l', NULL, 0);
			}
			break;
		}
		case 'C': /* the status page again, in place of the picture */
			haveLcd = false;
			on = reply(sock, 'c', NULL, 0);
			break;
		case 'B':
			reply(sock, 'b', NULL, 0);
			vmupro_snprintf(line2, sizeof(line2), "the server said goodbye");
			on = false;
			break;
		default:
			on = reply(sock, '?', NULL, 0);
			break;
		}
		/* (B held between messages ends it: the server pings several times a second) */
		buttons_read();
		if (heldNow & (1u << Btn_B)) {
			vmupro_snprintf(line2, sizeof(line2), "stopped with B");
			on = false;
		}
		if (!haveLcd && (nMsgs & 15) == 0) draw();
	}
	free(msg);
	haveLcd = false;
}

static void connect_and_serve(void) {
	if (!host[0]) {
		vmupro_snprintf(line1, sizeof(line1), "no address: write it in");
		vmupro_snprintf(line2, sizeof(line2), CONFIG);
		return;
	}
	vmupro_snprintf(line1, sizeof(line1), "connecting...");
	line2[0] = line3[0] = 0;
	draw();
	struct addrinfo hints;
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	struct addrinfo* res = NULL;
	int err = getaddrinfo(host, port, &hints, &res);
	if (err != 0 || !res) {
		vmupro_snprintf(line1, sizeof(line1), "address not found (%d)", err);
		vmupro_snprintf(line2, sizeof(line2), "is Wi-Fi joined?");
		return;
	}
	int sock = socket(res->ai_family, res->ai_socktype, 0);
	if (sock < 0) {
		vmupro_snprintf(line1, sizeof(line1), "no socket (errno %d)", errno);
		freeaddrinfo(res);
		return;
	}
	if (connect(sock, res->ai_addr, res->ai_addrlen) != 0) {
		vmupro_snprintf(line1, sizeof(line1), "no answer (errno %d)", errno);
		vmupro_snprintf(line2, sizeof(line2), "is server.py running?");
		close(sock);
		freeaddrinfo(res);
		return;
	}
	freeaddrinfo(res);
	vmupro_log(VMUPRO_LOG_INFO, TAG, "connected to %s:%s", host, port);
	vmupro_snprintf(line1, sizeof(line1), "connected");
	draw();
	serve(sock);
	close(sock);
	vmupro_snprintf(line1, sizeof(line1), "Press A to connect");
	vmupro_log(VMUPRO_LOG_INFO, TAG, "done: %s", line2);
}

void app_main(void) {
	vmupro_log(VMUPRO_LOG_INFO, TAG, "starting");
	read_config();
	vmupro_start_double_buffer_renderer();
	bool running = true;
	while (running) {
		buttons_read();
		if (button_down(Btn_A)) connect_and_serve();
		if (want_exit()) running = false;
		draw();
		vmupro_sleep_ms(16);
	}
	vmupro_stop_double_buffer_renderer();
	vmupro_log(VMUPRO_LOG_INFO, TAG, "exiting");
}
