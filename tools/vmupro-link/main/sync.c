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

static char last[48] = "";
static unsigned long cards_in, cards_out;

/* ---- the screen: text on the VMU's own 48 x 32 dots (the owner, Dec 20,
 * 2026: "make the text look like it's on a real 48x32 screen", larger),
 * in a 3 x 5 font of capitals, each dot 5 x 5 on the VMU Pro's 240 across
 * (4 x 4 lit, a line of glass between dots, as an LCD's) */
#define LCD_W 48
#define LCD_H 32
#define DOT 5
#define LCD_TOP 16
static uint8_t lcd[LCD_H][LCD_W];

/* a glyph: its width (1 to 3) and its 5 rows, each the low 3 bits, the left dot the highest */
static int glyph(char c, uint8_t rows[5]) {
	static const struct {
		char c;
		uint8_t w, r[5];
	} font[] = {
		{ '0', 3, { 7, 5, 5, 5, 7 } }, { '1', 3, { 2, 6, 2, 2, 7 } }, { '2', 3, { 7, 1, 7, 4, 7 } }, { '3', 3, { 7, 1, 7, 1, 7 } },
		{ '4', 3, { 5, 5, 7, 1, 1 } }, { '5', 3, { 7, 4, 7, 1, 7 } }, { '6', 3, { 7, 4, 7, 5, 7 } }, { '7', 3, { 7, 1, 1, 1, 1 } },
		{ '8', 3, { 7, 5, 7, 5, 7 } }, { '9', 3, { 7, 5, 7, 1, 7 } }, { 'A', 3, { 2, 5, 7, 5, 5 } }, { 'B', 3, { 6, 5, 6, 5, 6 } },
		{ 'C', 3, { 3, 4, 4, 4, 3 } }, { 'D', 3, { 6, 5, 5, 5, 6 } }, { 'E', 3, { 7, 4, 6, 4, 7 } }, { 'F', 3, { 7, 4, 6, 4, 4 } },
		{ 'G', 3, { 3, 4, 5, 5, 3 } }, { 'H', 3, { 5, 5, 7, 5, 5 } }, { 'I', 3, { 7, 2, 2, 2, 7 } }, { 'J', 3, { 1, 1, 1, 5, 2 } },
		{ 'K', 3, { 5, 5, 6, 5, 5 } }, { 'L', 3, { 4, 4, 4, 4, 7 } }, { 'M', 3, { 5, 7, 7, 5, 5 } }, { 'N', 3, { 6, 5, 5, 5, 5 } },
		{ 'O', 3, { 2, 5, 5, 5, 2 } }, { 'P', 3, { 6, 5, 6, 4, 4 } }, { 'Q', 3, { 2, 5, 5, 6, 3 } }, { 'R', 3, { 6, 5, 6, 5, 5 } },
		{ 'S', 3, { 3, 4, 2, 1, 6 } }, { 'T', 3, { 7, 2, 2, 2, 2 } }, { 'U', 3, { 5, 5, 5, 5, 7 } }, { 'V', 3, { 5, 5, 5, 5, 2 } },
		{ 'W', 3, { 5, 5, 7, 7, 5 } }, { 'X', 3, { 5, 5, 2, 5, 5 } }, { 'Y', 3, { 5, 5, 2, 2, 2 } }, { 'Z', 3, { 7, 1, 2, 4, 7 } },
		{ '.', 1, { 0, 0, 0, 0, 1 } }, { ':', 1, { 0, 1, 0, 1, 0 } }, { '!', 1, { 1, 1, 1, 0, 1 } }, { '-', 3, { 0, 0, 7, 0, 0 } },
		{ '?', 3, { 7, 1, 2, 0, 2 } }, { '/', 3, { 1, 1, 2, 4, 4 } },
	};
	if (c >= 'a' && c <= 'z') c = (char) (c - 'a' + 'A');
	for (unsigned i = 0; i < sizeof(font) / sizeof(font[0]); ++i)
		if (font[i].c == c) {
			memcpy(rows, font[i].r, 5);
			return font[i].w;
		}
	memset(rows, 0, 5);
	return 2; /* (a space, or a character the font hasn't: a gap) */
}

/* a line of text's width in dots (a dot between glyphs) */
static int text_w(const char* t) {
	int w = 0;
	uint8_t r[5];
	for (; *t; ++t) w += glyph(*t, r) + (t[1] ? 1 : 0);
	return w;
}

/* a line of text onto the 48 x 32 dots, its top at y, centred (x < 0) or from x */
static void lcd_text(int x, int y, const char* t) {
	uint8_t r[5];
	if (x < 0) x = (LCD_W - text_w(t)) / 2;
	for (; *t; ++t) {
		int w = glyph(*t, r);
		for (int row = 0; row < 5; ++row)
			for (int col = 0; col < w; ++col)
				if (r[row] >> (w - 1 - col) & 1) {
					int px = x + col, py = y + row;
					if (px >= 0 && px < LCD_W && py >= 0 && py < LCD_H) lcd[py][px] = 1;
				}
		x += w + 1;
	}
}

/* the lines: its name, its address (two lines where it's too long for one),
 * what it's doing */
static char ipText[24] = "NOT KNOWN";
static char line4[16] = "WAITING FOR", line5[16] = "RETRODS";

static void draw(void) {
	memset(lcd, 0, sizeof(lcd));
	lcd_text(-1, 0, "RETRODS SYNC");
	if (text_w(ipText) <= LCD_W) {
		lcd_text(-1, 7, "IP ADDRESS:");
		lcd_text(-1, 13, ipText);
	} else {
		/* (192.168.100.200: cut after its second dot) */
		char a[24], b2[24];
		int dots = 0, k = 0;
		for (; ipText[k] && dots < 2; ++k)
			if (ipText[k] == '.') ++dots;
		memcpy(a, ipText, (size_t) k), a[k] = 0;
		vmupro_snprintf(b2, sizeof(b2), "%s", ipText + k);
		lcd_text(-1, 7, a);
		lcd_text(-1, 13, b2);
	}
	lcd_text(-1, 20, line4);
	lcd_text(-1, 26, line5);

	/* A rectangle for each run of dots down a column, then the lines of
	 * glass between rows drawn over them: about 300 drawing commands. The
	 * firmware takes about 512 a frame and drops the rest (one a dot, about
	 * 650, lost "LEAVE"; vmupro_blit_buffer_at isn't exported: the owner,
	 * Dec 20, 2026). */
	vmupro_display_clear(GLASS);
	for (int x = 0; x < LCD_W; ++x)
		for (int y = 0; y < LCD_H; ++y) {
			if (!lcd[y][x]) continue;
			int y1 = y;
			while (y1 + 1 < LCD_H && lcd[y1 + 1][x]) ++y1;
			vmupro_draw_fill_rect(x * DOT, LCD_TOP + y * DOT, x * DOT + DOT - 2, LCD_TOP + y1 * DOT + DOT - 2, INK);
			y = y1;
		}
	for (int y = 0; y + 1 < LCD_H; ++y) vmupro_draw_fill_rect(0, LCD_TOP + y * DOT + DOT - 1, 239, LCD_TOP + y * DOT + DOT - 1, GLASS);
	/* under the glass: how to leave, in the same dots, 3 x 3 (2 x 2 lit) */
	/* (its own grid: at 56 dots it's wider than the screen's 48) */
	static uint8_t foot[5][80];
	memset(foot, 0, sizeof(foot));
	const char* bye = "HOLD B TO LEAVE";
	int bw = text_w(bye), bx = (240 - bw * 3) / 2, fx = 0;
	uint8_t r[5];
	for (const char* t = bye; *t; ++t) {
		int gw = glyph(*t, r);
		for (int row = 0; row < 5; ++row)
			for (int col = 0; col < gw; ++col)
				if ((r[row] >> (gw - 1 - col) & 1) && fx + col < 80) foot[row][fx + col] = 1;
		fx += gw + 1;
	}
	for (int x = 0; x < bw && x < 80; ++x)
		for (int y = 0; y < 5; ++y) {
			if (!foot[y][x]) continue;
			int y1 = y;
			while (y1 + 1 < 5 && foot[y1 + 1][x]) ++y1;
			vmupro_draw_fill_rect(bx + x * 3, 210 + y * 3, bx + x * 3 + 1, 210 + y1 * 3 + 1, INK);
			y = y1;
		}
	for (int y = 0; y < 4; ++y) vmupro_draw_fill_rect(bx, 210 + y * 3 + 2, bx + bw * 3, 210 + y * 3 + 2, GLASS);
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
	vmupro_snprintf(line5, sizeof(line5), "SENT %lu GOT %lu", cards_out, cards_in);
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
	vmupro_snprintf(ipText, sizeof(ipText), "%s", a);
	for (char* c = ipText; *c; ++c)
		if (*c >= 'a' && *c <= 'z') *c = (char) (*c - 'a' + 'A');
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
	ip_show(a[0] ? a : "not known");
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
	memcpy(was, ipText, sizeof(ipText));
	ip_show(t);
	if (memcmp(was, ipText, sizeof(ipText))) {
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
		memcpy(was, ipText, sizeof(ipText));
		ip_show("finding...");
		draw();
		memcpy(ipText, was, sizeof(ipText));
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
		vmupro_snprintf(line4, sizeof(line4), "NO MEMORY"), line5[0] = 0;
	} else if (listener < 0 || bind(listener, (struct sockaddr*) &me, sizeof(me)) != 0 || listen(listener, 1) != 0) {
		vmupro_log(VMUPRO_LOG_INFO, TAG, "can't listen (errno %d)", errno);
		vmupro_snprintf(line4, sizeof(line4), "NO WI-FI?");
		vmupro_snprintf(line5, sizeof(line5), "SEE SETTINGS");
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
		vmupro_snprintf(line4, sizeof(line4), "SYNCING...");
		vmupro_snprintf(line5, sizeof(line5), "SENT %lu GOT %lu", cards_out, cards_in);
		char from_text[32];
		vmupro_snprintf(from_text, sizeof(from_text), "RetroDS at %lu.%lu.%lu.%lu", (unsigned long) (a >> 24), (unsigned long) (a >> 16 & 255),
		                (unsigned long) (a >> 8 & 255), (unsigned long) (a & 255));
		vmupro_log(VMUPRO_LOG_INFO, TAG, "connected: %s", from_text);
		draw();
		/* (an answer RetroDS doesn't follow within 30 s: the link's gone) */
		struct timeval tv = { 30, 0 };
		setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
		sync_serve(c, &host, buf, card);
		close(c);
		vmupro_snprintf(line4, sizeof(line4), "WAITING FOR");
		vmupro_snprintf(line5, sizeof(line5), "RETRODS");
	}
	if (listener >= 0) close(listener);
	free(buf);
	free(card);
	vmupro_stop_double_buffer_renderer();
	vmupro_log(VMUPRO_LOG_INFO, TAG, "exiting");
}
