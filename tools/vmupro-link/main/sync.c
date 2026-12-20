/* RetroDS Sync: RetroDS's app for the 8BitMods VMU Pro (issue #175). It
 * waits for RetroDS on the same Wi-Fi network to connect, then reads and
 * writes the Dreamcast games' cards RetroDS asks for (sync_proto.c: what
 * it answers, and why only whole cards by known names). The player opens
 * it when they sync, and leaves it by holding B.
 *
 * Its screen is the VMU's: dark ink on its grey-green, monochrome (the
 * owner, Dec 19, 2026: "the VMU style, i.e. monochrome").
 *
 * Only functions the firmware exports are called (findings.md, Dec 19
 * and 20, 2026: the probes): socket, bind, listen, accept, setsockopt,
 * getsockname, recv, send, close, and the SDK's own. */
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
static char ipLine[48] = "IP Address: ...";
static char last[48] = "";
static unsigned long cards_in, cards_out;

/* (the owner, Dec 20, 2026: the address and the state, the port left out,
 * larger text than the SDK's small font) */
static void draw(void) {
	vmupro_display_clear(GLASS);
	vmupro_set_font(VMUPRO_FONT_GABARITO_22x24);
	vmupro_draw_text("RetroDS Sync", 12, 12, INK, GLASS);
	vmupro_draw_fill_rect(12, 46, 228, 47, INK);
	vmupro_set_font(VMUPRO_FONT_OPEN_SANS_15x18);
	vmupro_draw_text(ipLine, 12, 62, INK, GLASS);
	vmupro_draw_text(status, 12, 92, INK, GLASS);
	if (detail[0]) vmupro_draw_text(detail, 12, 118, INK, GLASS);
	if (last[0]) vmupro_draw_text(last, 12, 144, INK, GLASS);
	if (cards_in || cards_out) {
		char counts[48];
		vmupro_snprintf(counts, sizeof(counts), "%lu sent, %lu taken", cards_out, cards_in);
		vmupro_draw_text(counts, 12, 170, INK, GLASS);
	}
	vmupro_draw_fill_rect(12, 206, 228, 207, INK);
	vmupro_draw_text("Hold B to leave", 12, 214, INK, GLASS);
	vmupro_push_double_buffer_frame();
}

/* The buttons by vmupro_btn_held only: on firmware 2.1.1
 * vmupro_btn_pressed didn't see B (findings.md, Dec 19, 2026). B held half
 * a second leaves; A and B together is the firmware's own way out. */
static uint64_t b_since; /* when B was first held (0: it isn't) */
static void buttons_read(void) {
	vmupro_btn_read();
	if (!vmupro_btn_held(Btn_B)) b_since = 0;
	else if (!b_since) b_since = vmupro_get_time_us();
}
/* B held half a second, by the clock (by turns of the loop it was six:
 * each waits on accept, the owner, Dec 20, 2026) */
static bool want_exit(void) { return b_since && vmupro_get_time_us() - b_since >= 500000; }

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

/* Its own address. The firmware gives an app none until a device has
 * connected (a connected socket's getsockname; esp_netif isn't exported,
 * and a UDP socket's says 0.0.0.0: the probes, Dec 20, 2026), so the last
 * one seen is kept on the SD card and shown at start (a home router almost
 * always gives a device the same one). */
#define ADDRESS_FILE "/sdcard/retrods-sync.txt"
static void ip_show(const char* a) {
	vmupro_snprintf(ipLine, sizeof(ipLine), "IP Address: %s", a);
}
static void ip_load(void) {
	char a[24] = "";
	FILE* f = fopen(ADDRESS_FILE, "rb");
	if (f) {
		size_t n = fread(a, 1, sizeof(a) - 1, f);
		fclose(f);
		a[n] = 0;
		for (size_t i = 0; i < n; ++i)
			if (a[i] == '\r' || a[i] == '\n') a[i] = 0;
	}
	ip_show(a[0] ? a : "not known yet");
}
static void ip_from(int sock);
/* The address at start (the owner, Dec 20, 2026: shown so it can be typed
 * on the Duo; "Pinging cloudflare is hard to justify???"): a TCP connection
 * to 1.1.1.1, port 443, nothing sent, closed once it answers; the stack
 * chose our address for it. Blocking (the firmware has no fcntl or ioctl):
 * at once without Wi-Fi, about a minute on a network with no internet,
 * after which the remembered address stays. */
static void ip_lookup(void) {
	int s = socket(AF_INET, SOCK_STREAM, 0);
	if (s < 0) return;
	struct sockaddr_in to;
	memset(&to, 0, sizeof(to));
	to.sin_family = AF_INET;
	to.sin_port = htons(443);
	to.sin_addr.s_addr = htonl(0x01010101u);
	if (connect(s, (struct sockaddr*) &to, sizeof(to)) == 0) ip_from(s);
	else vmupro_log(VMUPRO_LOG_INFO, TAG, "no address from 1.1.1.1 (errno %d)", errno);
	close(s);
}

static void ip_from(int sock) {
	struct sockaddr_in me;
	socklen_t len = sizeof(me);
	memset(&me, 0, sizeof(me));
	if (getsockname(sock, (struct sockaddr*) &me, &len) != 0) return;
	uint32_t a = ntohl(me.sin_addr.s_addr);
	if (!a) return;
	char t[24];
	vmupro_snprintf(t, sizeof(t), "%lu.%lu.%lu.%lu", (unsigned long) (a >> 24), (unsigned long) (a >> 16 & 255), (unsigned long) (a >> 8 & 255),
	                (unsigned long) (a & 255));
	char was[48];
	memcpy(was, ipLine, sizeof(was));
	ip_show(t);
	if (memcmp(was, ipLine, sizeof(was))) {
		FILE* f = fopen(ADDRESS_FILE, "wb");
		if (f) fwrite(t, 1, strlen(t), f), fclose(f);
	}
}

void app_main(void) {
	vmupro_log(VMUPRO_LOG_INFO, TAG, "starting");
	ip_load();
	vmupro_start_double_buffer_renderer();
	{
		/* (the address: "finding..." on the screen while it's looked up) */
		char was[48];
		memcpy(was, ipLine, sizeof(was));
		ip_show("finding...");
		draw();
		memcpy(ipLine, was, sizeof(ipLine));
		ip_lookup();
	}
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
		/* (accept gives up every 50 ms, so B is seen while it waits) */
		struct timeval tv = { 0, 50 * 1000 };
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
		ip_from(c);
		uint32_t a = ntohl(from.sin_addr.s_addr);
		vmupro_snprintf(status, sizeof(status), "Syncing with RetroDS");
		vmupro_snprintf(detail, sizeof(detail), "RetroDS at %lu.%lu.%lu.%lu", (unsigned long) (a >> 24), (unsigned long) (a >> 16 & 255),
		                (unsigned long) (a >> 8 & 255), (unsigned long) (a & 255));
		vmupro_log(VMUPRO_LOG_INFO, TAG, "connected: %s", detail);
		draw();
		/* (an answer RetroDS doesn't follow within 30 s: the link's gone) */
		struct timeval tv = { 30, 0 };
		setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
		sync_serve(c, &host, buf, card);
		close(c);
		vmupro_snprintf(status, sizeof(status), "Waiting for RetroDS");
		detail[0] = 0;
	}
	if (listener >= 0) close(listener);
	free(buf);
	free(card);
	vmupro_stop_double_buffer_renderer();
	vmupro_log(VMUPRO_LOG_INFO, TAG, "exiting");
}
