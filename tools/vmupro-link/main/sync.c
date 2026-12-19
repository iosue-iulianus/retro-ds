/* RetroDS Sync: RetroDS's app for the 8BitMods VMU Pro (issue #175). It
 * waits for RetroDS on the same Wi-Fi network to connect, then reads and
 * writes the Dreamcast games' cards RetroDS asks for (sync_proto.c: what
 * it answers, and why only whole cards by known names). The player opens
 * it when they sync, and leaves it by holding B.
 *
 * Its screen is the VMU's: dark ink on its grey-green, monochrome (the
 * owner, Dec 19, 2026: "the VMU style, i.e. monochrome").
 *
 * Only functions the firmware exports are called (findings.md, Dec 19,
 * 2026: the probes): socket, bind, listen, accept, setsockopt, recv, send,
 * close, and the SDK's own. No getsockname (untested), so it shows the
 * address of the device that connected, not its own. */
#include "vmupro_sdk.h"

#include "sync_proto.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

static const char* TAG = "[RetroDSSync]";

#define INK VMUPRO_COLOR_VMUINK
#define GLASS VMUPRO_COLOR_VMUGREEN

static char status[48] = "Waiting for RetroDS";
static char detail[48] = "";
static char last[48] = "";
static unsigned long cards_in, cards_out;

static void draw(void) {
	vmupro_display_clear(GLASS);
	vmupro_set_font(VMUPRO_FONT_MEDIUM);
	vmupro_draw_text("RetroDS Sync", 12, 12, INK, GLASS);
	vmupro_draw_fill_rect(12, 40, 228, 41, INK);
	vmupro_set_font(VMUPRO_FONT_SMALL);
	vmupro_draw_text(status, 12, 64, INK, GLASS);
	vmupro_draw_text(detail, 12, 88, INK, GLASS);
	vmupro_draw_text(last, 12, 112, INK, GLASS);
	char counts[48];
	vmupro_snprintf(counts, sizeof(counts), "%lu cards sent, %lu taken", cards_out, cards_in);
	vmupro_draw_text(counts, 12, 160, INK, GLASS);
	vmupro_draw_fill_rect(12, 206, 228, 207, INK);
	vmupro_draw_text("Hold B to leave", 12, 216, INK, GLASS);
	vmupro_push_double_buffer_frame();
}

/* The buttons by vmupro_btn_held only: on firmware 2.1.1
 * vmupro_btn_pressed didn't see B (findings.md, Dec 19, 2026). B held half
 * a second leaves; A and B together is the firmware's own way out. */
static int b_frames;
static void buttons_read(void) {
	vmupro_btn_read();
	b_frames = vmupro_btn_held(Btn_B) ? b_frames + 1 : 0;
}
static bool want_exit(void) { return b_frames >= 30; }

static bool fs_exists(const char* path) { return vmupro_file_exists(path); }
static long fs_size(const char* path) { return (long) vmupro_get_file_size(path); }
static void fs_make_folder(const char* path) { vmupro_create_folder(path); }
static void said(const char* what) {
	vmupro_snprintf(last, sizeof(last), "%s", what);
	vmupro_log(VMUPRO_LOG_INFO, TAG, "%s", what);
	/* (memcmp, not strcmp: the firmware's exports are proven for memcmp) */
	if (!memcmp(what, "sent a card", 12)) ++cards_out;
	if (!memcmp(what, "took a card", 12)) ++cards_in;
	draw();
}
static bool stop(void) {
	buttons_read();
	return vmupro_btn_held(Btn_B);
}

void app_main(void) {
	vmupro_log(VMUPRO_LOG_INFO, TAG, "starting");
	vmupro_start_double_buffer_renderer();
	uint8_t* buf = malloc(SYNC_MSG_MAX);
	uint8_t* card = malloc(SYNC_CARD_BYTES);
	int listener = socket(AF_INET, SOCK_STREAM, 0);
	struct sockaddr_in me;
	memset(&me, 0, sizeof(me));
	me.sin_family = AF_INET;
	me.sin_port = htons(SYNC_PORT);
	me.sin_addr.s_addr = htonl(INADDR_ANY);
	if (!buf || !card) {
		vmupro_snprintf(status, sizeof(status), "Not enough memory");
	} else if (listener < 0 || bind(listener, (struct sockaddr*) &me, sizeof(me)) != 0 || listen(listener, 1) != 0) {
		vmupro_snprintf(status, sizeof(status), "Can't wait for RetroDS (%d)", errno);
		vmupro_snprintf(detail, sizeof(detail), "Is Wi-Fi on in Settings?");
	} else {
		vmupro_snprintf(detail, sizeof(detail), "Port %d, on this Wi-Fi network", SYNC_PORT);
		/* (accept gives up every 200 ms, so B is seen while it waits) */
		struct timeval tv = { 0, 200 * 1000 };
		setsockopt(listener, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	}
	SyncHost host = { "/sdcard", fs_exists, fs_size, fs_make_folder, said, stop };
	bool running = true;
	while (running) {
		draw();
		buttons_read();
		if (want_exit()) break;
		if (listener < 0 || !buf || !card) {
			vmupro_sleep_ms(16);
			continue;
		}
		struct sockaddr_in from;
		socklen_t from_n = sizeof(from);
		int c = accept(listener, (struct sockaddr*) &from, &from_n);
		if (c < 0) continue;
		uint32_t a = ntohl(from.sin_addr.s_addr);
		vmupro_snprintf(status, sizeof(status), "Syncing with RetroDS");
		vmupro_snprintf(detail, sizeof(detail), "at %lu.%lu.%lu.%lu", (unsigned long) (a >> 24), (unsigned long) (a >> 16 & 255),
		                (unsigned long) (a >> 8 & 255), (unsigned long) (a & 255));
		vmupro_log(VMUPRO_LOG_INFO, TAG, "connected: %s", detail);
		draw();
		/* (an answer RetroDS doesn't follow within 30 s: the link's gone) */
		struct timeval tv = { 30, 0 };
		setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
		sync_serve(c, &host, buf, card);
		close(c);
		vmupro_snprintf(status, sizeof(status), "Waiting for RetroDS");
		vmupro_snprintf(detail, sizeof(detail), "Port %d, on this Wi-Fi network", SYNC_PORT);
	}
	if (listener >= 0) close(listener);
	free(buf);
	free(card);
	vmupro_stop_double_buffer_renderer();
	vmupro_log(VMUPRO_LOG_INFO, TAG, "exiting");
}
