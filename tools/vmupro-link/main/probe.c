/* Probes for the VMU Pro's firmware (issue #171; throwaway): one tiny app
 * for each function RetroDS's link would like and the SDK's pages don't
 * list. The firmware's loader gives an app its functions; if it has no
 * such function the app doesn't start (or says so), and that is the
 * answer. Each probe that starts says what it found on the screen and in
 * the log, and waits for B.
 *
 * Built one at a time: PROBE=readdir ./build.sh (build.sh lists them). */
#include "vmupro_sdk.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include "lwip/netif.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <dirent.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>

static const char* TAG = "[RetroDSProbe]";
static char lines[8][40];
static int nLines;

static void say(const char* text) {
	if (nLines < 8) vmupro_snprintf(lines[nLines++], sizeof(lines[0]), "%s", text);
	vmupro_log(VMUPRO_LOG_INFO, TAG, "%s: %s", PROBE_NAME, text);
}

static void probe(void) {
	char t[40];
#if defined(PROBE_readdir)
	/* the folders in /sdcard/Dreamcast: the games that have a card */
	DIR* d = opendir("/sdcard/Dreamcast");
	if (!d) {
		say("opendir: can't open");
		return;
	}
	int n = 0;
	struct dirent* e;
	while ((e = readdir(d)) != NULL) {
		if (n < 5) say(e->d_name);
		++n;
	}
	closedir(d);
	vmupro_snprintf(t, sizeof(t), "%d entries", n);
	say(t);
#elif defined(PROBE_stat)
	struct stat st;
	int r = stat("/sdcard/Dreamcast", &st);
	vmupro_snprintf(t, sizeof(t), "stat %d, mode %o", r, (unsigned) st.st_mode);
	say(t);
	vmupro_snprintf(t, sizeof(t), "mtime %ld", (long) st.st_mtime);
	say(t);
#elif defined(PROBE_udp)
	/* a broadcast the server can answer: finding RetroDS without an address typed in */
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	int on = 1;
	int r = setsockopt(s, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
	struct sockaddr_in to;
	memset(&to, 0, sizeof(to));
	to.sin_family = AF_INET;
	to.sin_port = htons(37401);
	to.sin_addr.s_addr = htonl(INADDR_BROADCAST);
	int k = sendto(s, "retrods-link?", 13, 0, (struct sockaddr*) &to, sizeof(to));
	vmupro_snprintf(t, sizeof(t), "sock %d opt %d sent %d", s, r, k);
	say(t);
	struct timeval tv = { 3, 0 };
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	char buf[64];
	struct sockaddr_in from;
	socklen_t fromN = sizeof(from);
	k = recvfrom(s, buf, sizeof(buf) - 1, 0, (struct sockaddr*) &from, &fromN);
	if (k > 0) {
		buf[k] = 0;
		say(buf);
		say(inet_ntoa(from.sin_addr));
	} else {
		vmupro_snprintf(t, sizeof(t), "no answer (errno %d)", errno);
		say(t);
	}
	close(s);
#elif defined(PROBE_listen)
	/* the other way round: RetroDS connecting to the VMU Pro */
	int s = socket(AF_INET, SOCK_STREAM, 0);
	struct sockaddr_in me;
	memset(&me, 0, sizeof(me));
	me.sin_family = AF_INET;
	me.sin_port = htons(37402);
	me.sin_addr.s_addr = htonl(INADDR_ANY);
	int b = bind(s, (struct sockaddr*) &me, sizeof(me));
	int l = listen(s, 1);
	vmupro_snprintf(t, sizeof(t), "bind %d listen %d", b, l);
	say(t);
	struct timeval tv = { 20, 0 };
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	say("waiting 20 s on 37402");
	int c = accept(s, NULL, NULL);
	vmupro_snprintf(t, sizeof(t), "accept %d (errno %d)", c, errno);
	say(t);
	if (c >= 0) close(c);
	close(s);
#elif defined(PROBE_select)
	int s = socket(AF_INET, SOCK_STREAM, 0);
	fd_set r;
	FD_ZERO(&r);
	FD_SET(s, &r);
	struct timeval tv = { 0, 100000 };
	int k = select(s + 1, &r, NULL, NULL, &tv);
	vmupro_snprintf(t, sizeof(t), "select %d (errno %d)", k, errno);
	say(t);
	close(s);
#elif defined(PROBE_timeout)
	/* a receive that gives up: what lets the app's buttons work while it waits */
	int s = socket(AF_INET, SOCK_STREAM, 0);
	struct timeval tv = { 0, 100000 };
	int r = setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	int one = 1;
	int r2 = setsockopt(s, IPPROTO_TCP, 1 /* TCP_NODELAY */, &one, sizeof(one));
	vmupro_snprintf(t, sizeof(t), "rcvtimeo %d nodelay %d", r, r2);
	say(t);
	close(s);
#elif defined(PROBE_clock)
	/* the real time (the VMU Pro sets its clock over Wi-Fi): for a save's date */
	time_t now = time(NULL);
	vmupro_snprintf(t, sizeof(t), "time %ld", (long) now);
	say(t);
	struct timeval tv;
	gettimeofday(&tv, NULL);
	vmupro_snprintf(t, sizeof(t), "gettimeofday %ld", (long) tv.tv_sec);
	say(t);
#elif defined(PROBE_rename)
	/* a card written whole beside the old one, then put in its place */
	vmupro_create_folder("/sdcard/Dreamcast/RDSTEST");
	FILE* f = fopen("/sdcard/Dreamcast/RDSTEST/probe.tmp", "wb");
	if (f) fwrite("x", 1, 1, f), fclose(f);
	int r = rename("/sdcard/Dreamcast/RDSTEST/probe.tmp", "/sdcard/Dreamcast/RDSTEST/probe.txt");
	int u = remove("/sdcard/Dreamcast/RDSTEST/probe.txt");
	vmupro_snprintf(t, sizeof(t), "rename %d remove %d", r, u);
	say(t);
#elif defined(PROBE_netif)
	/* (#175) the VMU Pro's own address from the Wi-Fi interface: ESP-IDF's
	 * esp_netif, declared here (its header isn't in the SDK) */
	typedef struct {
		uint32_t ip, netmask, gw; /* (esp_netif_ip_info_t: lwIP's addresses, network byte order) */
	} ip_info_t;
	extern void* esp_netif_get_handle_from_ifkey(const char* key);
	extern int esp_netif_get_ip_info(void* netif, ip_info_t* info);
	void* nif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
	vmupro_snprintf(t, sizeof(t), "WIFI_STA_DEF: %s", nif ? "found" : "none");
	say(t);
	ip_info_t ii;
	memset(&ii, 0, sizeof(ii));
	int r = nif ? esp_netif_get_ip_info(nif, &ii) : -1;
	uint32_t a = ii.ip;
	vmupro_snprintf(t, sizeof(t), "get_ip_info %d", r);
	say(t);
	vmupro_snprintf(t, sizeof(t), "IP %lu.%lu.%lu.%lu", (unsigned long) (a & 255), (unsigned long) (a >> 8 & 255), (unsigned long) (a >> 16 & 255),
	                (unsigned long) (a >> 24));
	say(t);
#elif defined(PROBE_sockname)
	/* (#175) the VMU Pro's own address from a connected socket: a UDP
	 * socket aimed outside (nothing sent), then a TCP connection accepted
	 * on port 37421 (connect to it from the PC) */
	int u = socket(AF_INET, SOCK_DGRAM, 0);
	struct sockaddr_in to, me;
	memset(&to, 0, sizeof(to));
	to.sin_family = AF_INET, to.sin_port = htons(9), to.sin_addr.s_addr = htonl(0xC0000201u);
	socklen_t len = sizeof(me);
	memset(&me, 0, sizeof(me));
	int c1 = connect(u, (struct sockaddr*) &to, sizeof(to)), g1 = getsockname(u, (struct sockaddr*) &me, &len);
	uint32_t a = ntohl(me.sin_addr.s_addr);
	vmupro_snprintf(t, sizeof(t), "udp %d %d: %lu.%lu.%lu.%lu", c1, g1, (unsigned long) (a >> 24), (unsigned long) (a >> 16 & 255),
	                (unsigned long) (a >> 8 & 255), (unsigned long) (a & 255));
	say(t);
	close(u);
	int s = socket(AF_INET, SOCK_STREAM, 0);
	memset(&me, 0, sizeof(me));
	me.sin_family = AF_INET, me.sin_port = htons(37421), me.sin_addr.s_addr = htonl(INADDR_ANY);
	bind(s, (struct sockaddr*) &me, sizeof(me));
	listen(s, 1);
	say("waiting on 37421 (20 s)");
	struct timeval tv = { 20, 0 };
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	int c = accept(s, NULL, NULL);
	if (c >= 0) {
		len = sizeof(me);
		memset(&me, 0, sizeof(me));
		int g2 = getsockname(c, (struct sockaddr*) &me, &len);
		a = ntohl(me.sin_addr.s_addr);
		vmupro_snprintf(t, sizeof(t), "tcp %d: %lu.%lu.%lu.%lu", g2, (unsigned long) (a >> 24), (unsigned long) (a >> 16 & 255),
		                (unsigned long) (a >> 8 & 255), (unsigned long) (a & 255));
		say(t);
		close(c);
	} else {
		say("no connection");
	}
	close(s);
#elif defined(PROBE_fcntl) || defined(PROBE_ioctl)
	/* (#175) its own address before any device connects: a TCP connection
	 * started toward a test address (192.0.2.1, nowhere) without waiting;
	 * the stack picks our address as it starts, getsockname reads it */
	int s = socket(AF_INET, SOCK_STREAM, 0);
#if defined(PROBE_fcntl)
	int fl = fcntl(s, F_GETFL, 0);
	int r = fcntl(s, F_SETFL, fl | O_NONBLOCK);
	vmupro_snprintf(t, sizeof(t), "fcntl %d %d", fl, r);
#else
	unsigned long one = 1;
	int r = ioctl(s, FIONBIO, &one);
	vmupro_snprintf(t, sizeof(t), "ioctl %d", r);
#endif
	say(t);
	struct sockaddr_in to, me;
	memset(&to, 0, sizeof(to));
	to.sin_family = AF_INET, to.sin_port = htons(9), to.sin_addr.s_addr = htonl(0xC0000201u);
	int c = connect(s, (struct sockaddr*) &to, sizeof(to));
	int e = errno;
	socklen_t len = sizeof(me);
	memset(&me, 0, sizeof(me));
	int g = getsockname(s, (struct sockaddr*) &me, &len);
	uint32_t a = ntohl(me.sin_addr.s_addr);
	vmupro_snprintf(t, sizeof(t), "connect %d e%d gsn %d", c, e, g);
	say(t);
	vmupro_snprintf(t, sizeof(t), "IP %lu.%lu.%lu.%lu", (unsigned long) (a >> 24), (unsigned long) (a >> 16 & 255), (unsigned long) (a >> 8 & 255),
	                (unsigned long) (a & 255));
	say(t);
	close(s);
#elif defined(PROBE_netifdef)
	/* (#175) lwIP's own record of the Wi-Fi interface: its address is the
	 * first field after the next pointer (network byte order) */
	const uint8_t* n = (const uint8_t*) netif_default; /* (lwIP's own declaration, through its headers) */
	vmupro_snprintf(t, sizeof(t), "netif_default %s", n ? "set" : "NULL");
	say(t);
	for (int off = 4; n && off <= 28; off += 8) {
		vmupro_snprintf(t, sizeof(t), "+%d %u.%u.%u.%u", off, n[off], n[off + 1], n[off + 2], n[off + 3]);
		say(t);
	}
#else
#error "PROBE=readdir, stat, udp, listen, select, timeout, clock, rename, netif, sockname, fcntl, ioctl or netifdef"
#endif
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

void app_main(void) {
	vmupro_start_double_buffer_renderer();
	say("started");
	probe();
	say("done: hold B to exit");
	bool running = true;
	while (running) {
		buttons_read();
		if (want_exit()) running = false;
		vmupro_display_clear(VMUPRO_COLOR_BLACK);
		vmupro_set_font(VMUPRO_FONT_MEDIUM);
		vmupro_draw_text("probe: " PROBE_NAME, 8, 8, VMUPRO_COLOR_ORANGE, VMUPRO_COLOR_BLACK);
		vmupro_set_font(VMUPRO_FONT_SMALL);
		for (int i = 0; i < nLines; ++i) vmupro_draw_text(lines[i], 8, 40 + i * 20, VMUPRO_COLOR_WHITE, VMUPRO_COLOR_BLACK);
		vmupro_push_double_buffer_frame();
		vmupro_sleep_ms(33);
	}
	vmupro_stop_double_buffer_renderer();
}
