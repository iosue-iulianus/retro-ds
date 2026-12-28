#include "vmupro.h"
#include "netgate.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define HELLO "retrods-sync 1"

static void put32(uint8_t* p, uint32_t v) {
	p[0] = (uint8_t) v, p[1] = (uint8_t) (v >> 8), p[2] = (uint8_t) (v >> 16), p[3] = (uint8_t) (v >> 24);
}
static uint32_t get32(const uint8_t* p) {
	return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}

static bool send_all(int sock, const void* data, size_t n) {
	const uint8_t* p = data;
	while (n) {
		ssize_t k = send(sock, p, n, MSG_NOSIGNAL);
		if (k <= 0) return false;
		p += k, n -= (size_t) k;
	}
	return true;
}

static bool recv_all(int sock, void* data, size_t n) {
	uint8_t* p = data;
	while (n) {
		ssize_t k = recv(sock, p, n, 0);
		if (k <= 0) return false;
		p += k, n -= (size_t) k;
	}
	return true;
}

static void lost(VmuPro* v, const char* doing) {
	snprintf(v->error, sizeof(v->error), "the VMU Pro stopped answering (%s)", doing);
	if (v->sock >= 0) close(v->sock);
	v->sock = -1;
}

/* one message there, its answer back into in (at most in_max bytes; its
 * length in *in_n). The answer's letter is the question's in lower case. */
static bool ask_now(VmuPro* v, char what, const uint8_t* a, size_t a_n, const uint8_t* b, size_t b_n,
                uint8_t* in, size_t in_max, size_t* in_n) {
	if (v->sock < 0) {
		snprintf(v->error, sizeof(v->error), "not connected to the VMU Pro");
		return false;
	}
	uint8_t head[5] = { (uint8_t) what };
	put32(head + 1, (uint32_t) (a_n + b_n));
	if (!send_all(v->sock, head, 5) || (a_n && !send_all(v->sock, a, a_n)) || (b_n && !send_all(v->sock, b, b_n))) {
		lost(v, "sending");
		return false;
	}
	if (!recv_all(v->sock, head, 5)) {
		lost(v, "waiting for its answer");
		return false;
	}
	uint32_t n = get32(head + 1);
	if (head[0] != (uint8_t) (what | 0x20) || n > in_max) {
		lost(v, "an answer it didn't expect");
		return false;
	}
	if (n && !recv_all(v->sock, in, n)) {
		lost(v, "reading its answer");
		return false;
	}
	*in_n = n;
	return true;
}

static bool ask(VmuPro* v, char what, const uint8_t* a, size_t a_n, const uint8_t* b, size_t b_n, uint8_t* in, size_t in_max, size_t* in_n) {
	if (!net_begin()) return false;
	bool ok = ask_now(v, what, a, a_n, b, b_n, in, in_max, in_n);
	net_end();
	return ok;
}

static void timeouts(int sock, int ms) {
	struct timeval tv = { ms / 1000, (ms % 1000) * 1000 };
	setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
	int one = 1;
	setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
}

/* start a connection without waiting for it */
static int start_connect(uint32_t addr, int port) {
	int s = socket(AF_INET, SOCK_STREAM, 0);
	if (s < 0) return -1;
	fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK);
	struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons((uint16_t) port) };
	to.sin_addr.s_addr = htonl(addr);
	if (connect(s, (struct sockaddr*) &to, sizeof(to)) != 0 && errno != EINPROGRESS) {
		close(s);
		return -1;
	}
	return s;
}

static bool connected(int s) {
	int err = 0;
	socklen_t len = sizeof(err);
	return getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0;
}

/* a connected socket's hello: is it RetroDS's app? */
static bool greet(VmuPro* v, int timeout_ms) {
	fcntl(v->sock, F_SETFL, fcntl(v->sock, F_GETFL) & ~O_NONBLOCK);
	timeouts(v->sock, timeout_ms);
	uint8_t in[64];
	size_t n = 0;
	if (!ask(v, 'H', NULL, 0, NULL, 0, in, sizeof(in) - 1, &n)) return false;
	in[n] = 0;
	if (n < strlen(HELLO) || memcmp(in, HELLO, strlen(HELLO))) {
		snprintf(v->error, sizeof(v->error), "something else answered there");
		close(v->sock);
		v->sock = -1;
		return false;
	}
	snprintf(v->who, sizeof(v->who), "%s", (char*) in);
	return true;
}

static bool connect_now(VmuPro* v, const char* host, int port, int timeout_ms) {
	memset(v, 0, sizeof(*v));
	v->sock = -1;
	struct in_addr a;
	if (inet_pton(AF_INET, host, &a) != 1) {
		snprintf(v->error, sizeof(v->error), "not an address: %.60s", host);
		return false;
	}
	int s = start_connect(ntohl(a.s_addr), port);
	if (s < 0) {
		snprintf(v->error, sizeof(v->error), "couldn't connect (%s)", strerror(errno));
		return false;
	}
	struct pollfd p = { s, POLLOUT, 0 };
	if (poll(&p, 1, timeout_ms) != 1 || !connected(s)) {
		snprintf(v->error, sizeof(v->error), "no answer at %.40s: is the RetroDS app open on the VMU Pro?", host);
		close(s);
		return false;
	}
	v->sock = s;
	return greet(v, timeout_ms);
}

bool vmupro_connect(VmuPro* v, const char* host, int port, int timeout_ms) {
	if (!net_begin()) return memset(v, 0, sizeof(*v)), v->sock = -1, false;
	bool ok = connect_now(v, host, port, timeout_ms);
	net_end();
	return ok;
}

/* this device's own address on its network: the route out's (no packet is
 * sent to connect a UDP socket) */
static bool own_address(uint32_t* addr) {
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0) return false;
	struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons(9) };
	inet_pton(AF_INET, "192.0.2.1", &to.sin_addr);
	struct sockaddr_in me;
	socklen_t len = sizeof(me);
	bool ok = connect(s, (struct sockaddr*) &to, sizeof(to)) == 0 && getsockname(s, (struct sockaddr*) &me, &len) == 0;
	close(s);
	if (ok) *addr = ntohl(me.sin_addr.s_addr);
	return ok && *addr && (*addr >> 24) != 127;
}

static bool find_now(int port, int timeout_ms, char* found, size_t size) {
	uint32_t me;
	found[0] = 0;
	if (!own_address(&me)) return false;
	struct pollfd p[254];
	uint32_t addr[254];
	int n = 0;
	for (uint32_t host = 1; host < 255; ++host) {
		uint32_t a = (me & 0xFFFFFF00u) | host;
		if (a == me) continue;
		int s = start_connect(a, port);
		if (s < 0) continue;
		p[n] = (struct pollfd) { s, POLLOUT, 0 };
		addr[n++] = a;
	}
	/* wait for the first to connect; anything that refuses drops out */
	bool done = false;
	struct timeval t0, t;
	gettimeofday(&t0, NULL);
	for (;;) {
		gettimeofday(&t, NULL);
		int left = timeout_ms - (int) ((t.tv_sec - t0.tv_sec) * 1000 + (t.tv_usec - t0.tv_usec) / 1000);
		if (left <= 0 || poll(p, (nfds_t) n, left) <= 0) break;
		for (int i = 0; i < n && !done; ++i) {
			if (p[i].fd < 0 || !p[i].revents) continue;
			if (connected(p[i].fd)) {
				VmuPro v = { .sock = p[i].fd };
				if (greet(&v, 2000)) {
					struct in_addr ia = { htonl(addr[i]) };
					inet_ntop(AF_INET, &ia, found, (socklen_t) size);
					vmupro_close(&v);
					done = true;
				}
				p[i].fd = -1; /* (closed by greet or vmupro_close) */
				continue;
			}
			close(p[i].fd);
			p[i].fd = -1;
		}
		if (done) break;
	}
	for (int i = 0; i < n; ++i)
		if (p[i].fd >= 0) close(p[i].fd);
	return done;
}

bool vmupro_find(int port, int timeout_ms, char* found, size_t size) {
	found[0] = 0;
	if (!net_begin()) return false;
	bool ok = find_now(port, timeout_ms, found, size);
	net_end();
	return ok;
}

/* a card's name in a message: the id's length, the id, the channel */
static size_t card_name(uint8_t* out, const char* id, int channel) {
	size_t len = strlen(id);
	if (len < 1 || len > 15 || channel < 1 || channel > 99) return 0;
	out[0] = (uint8_t) len;
	memcpy(out + 1, id, len);
	out[1 + len] = (uint8_t) channel;
	return len + 2;
}

long vmupro_card_size(VmuPro* v, const char* id, int channel) {
	uint8_t name[20], in[4];
	size_t name_n = card_name(name, id, channel), n = 0;
	v->error[0] = 0;
	if (!name_n) {
		snprintf(v->error, sizeof(v->error), "not a card's name: %.20s-%d", id, channel);
		return -1;
	}
	if (!ask(v, 'S', name, name_n, NULL, 0, in, sizeof(in), &n)) return -1;
	if (n != 4) {
		lost(v, "a size it didn't expect");
		return -1;
	}
	uint32_t size = get32(in);
	return size == 0xFFFFFFFFu ? 0 : (long) size;
}

bool vmupro_card_get(VmuPro* v, const char* id, int channel, uint8_t* data) {
	uint8_t name[20];
	size_t name_n = card_name(name, id, channel), n = 0;
	v->error[0] = 0;
	if (!name_n) {
		snprintf(v->error, sizeof(v->error), "not a card's name: %.20s-%d", id, channel);
		return false;
	}
	if (!ask(v, 'G', name, name_n, NULL, 0, data, VMUPRO_CARD_BYTES, &n)) return false;
	if (n == 0) return false; /* (not there) */
	if (n != VMUPRO_CARD_BYTES) {
		snprintf(v->error, sizeof(v->error), "its card %s-%d is %zu bytes, not a card's", id, channel, n);
		return false;
	}
	return true;
}

bool vmupro_card_put(VmuPro* v, const char* id, int channel, const uint8_t* data) {
	uint8_t name[20], in[4];
	size_t name_n = card_name(name, id, channel), n = 0;
	v->error[0] = 0;
	if (!name_n) {
		snprintf(v->error, sizeof(v->error), "not a card's name: %.20s-%d", id, channel);
		return false;
	}
	if (!ask(v, 'P', name, name_n, data, VMUPRO_CARD_BYTES, in, sizeof(in), &n)) return false;
	uint32_t result = n == 4 ? get32(in) : 99;
	static const char* why[] = { "", "the VMU Pro refused the card", "the VMU Pro couldn't write the card",
	                             "the card read back from the VMU Pro differs: it may be damaged" };
	if (result != 0) snprintf(v->error, sizeof(v->error), "%s", result < 4 ? why[result] : "an answer it didn't expect");
	return result == 0;
}

void vmupro_close(VmuPro* v) {
	if (v->sock >= 0) {
		uint8_t in[8];
		size_t n;
		ask(v, 'B', NULL, 0, NULL, 0, in, sizeof(in), &n);
		if (v->sock >= 0) close(v->sock);
	}
	v->sock = -1;
}
