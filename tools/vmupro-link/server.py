#!/usr/bin/env python3
"""The PC's side of the VMU Pro test (issue #171; a throwaway test).

The app on the VMU Pro (main/link.c, out/retrods-link.vmupack) connects
here over Wi-Fi; this asks it things and measures the answers:

  1. who it is, and 50 pings: how long a message takes there and back
  2. which games have a card on the VMU Pro (/sdcard/Dreamcast/<ID>/<ID>-1.vmu)
  3. one of those cards fetched (read only) and checked: the same layout
     as Flycast's VMU file? its saves listed
  4. a card made by Flycast sent to the test folder, fetched back and
     compared (/sdcard/Dreamcast/RDSTEST/RDSTEST-1.vmu: never anywhere else)
  5. VMU pictures sent as a game would (60 a second for 10 seconds): how
     late each is acknowledged, how long the VMU Pro takes to draw one
  6. pings until the app stops answering, each gap over a second said: for
     docking the VMU Pro in a controller with the app open

    tools/vmupro-link/server.py [--card FILE] [--ids MK51117,T1204N] [--out DIR] [--port 37400]

It also answers the probes: the udp probe's broadcast (port 37401), and
with --knock ADDRESS it connects to the listen probe (port 37402).

Start it, write the address it prints into retrods-link.txt on the VMU
Pro's SD card, open "RetroDS Link test" on the VMU Pro and press A.
"""
import argparse
import os
import socket
import struct
import sys
import threading
import time

VMU_W, VMU_H = 48, 32
CARD_BYTES = 131072
TEST_DIR = "/sdcard/Dreamcast/RDSTEST"
# the four test discs' product numbers, as the VMU Pro names a game's card
IDS = ["MK51117", "T1204N", "MK51052", "MK51062"]


def lan_addresses():
    out = []
    try:
        for info in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET):
            a = info[4][0]
            if not a.startswith("127.") and a not in out:
                out.append(a)
    except OSError:
        pass
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("192.0.2.1", 9))  # (no packet is sent: the route's own address)
        a = s.getsockname()[0]
        s.close()
        if a not in out:
            out.insert(0, a)
    except OSError:
        pass
    return out


class Link:
    def __init__(self, sock):
        self.sock = sock
        sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)

    def _recv(self, n):
        buf = b""
        while len(buf) < n:
            part = self.sock.recv(n - len(buf))
            if not part:
                raise ConnectionError("the VMU Pro closed the link")
            buf += part
        return buf

    def ask(self, what, payload=b"", timeout=20):
        self.sock.settimeout(timeout)
        self.sock.sendall(what.encode() + struct.pack("<I", len(payload)) + payload)
        head = self._recv(5)
        n = struct.unpack("<I", head[1:])[0]
        return chr(head[0]), self._recv(n) if n else b""

    def path(self, p):
        b = p.encode()
        return bytes([len(b)]) + b

    def size(self, p):
        _, data = self.ask("S", self.path(p))
        n = struct.unpack("<I", data)[0]
        return None if n == 0xFFFFFFFF else n

    def get(self, p):
        return self.ask("G", self.path(p), timeout=60)[1]

    def put(self, p, data):
        _, out = self.ask("P", self.path(p) + data, timeout=60)
        return struct.unpack("<I", out)[0]


def card_report(data):
    """a VMU image's layout and its saves, as lines; ok when it's laid out
    as a real VMU's (and Flycast's file) is"""
    lines = []
    if len(data) != CARD_BYTES:
        return False, ["%d bytes, not %d" % (len(data), CARD_BYTES)]
    root = data[255 * 512:256 * 512]
    magic = root[:16] == b"\x55" * 16
    fat, fat_n, dirb, dir_n = struct.unpack("<HHHH", root[0x46:0x4E])
    user = struct.unpack("<H", root[0x50:0x52])[0]
    lines.append("root block: magic %s, file table at %d, directory at %d (%d blocks), %d blocks for saves"
                 % ("ok" if magic else "MISSING", fat, dirb, dir_n, user))
    ok = magic and fat == 254 and dirb == 253
    if not ok:
        return False, lines
    for blk in range(dirb, dirb - dir_n, -1):
        for e in range(16):
            ent = data[blk * 512 + e * 32: blk * 512 + e * 32 + 32]
            if ent[0] not in (0x33, 0xCC):
                continue
            name = ent[4:16].decode("ascii", "replace").rstrip("\0 ")
            blocks = struct.unpack("<H", ent[0x18:0x1A])[0]
            d = ent[0x10:0x18]
            lines.append("  %-12s %3d blocks, %s, %02x%02x-%02x-%02x %02x:%02x%s"
                         % (name, blocks, "a game" if ent[0] == 0xCC else "a save", d[0], d[1], d[2], d[3], d[4], d[5],
                            ", copy protected" if ent[1] == 0xFF else ""))
    return True, lines


def picture(i):
    """a VMU picture, 6 bytes a row, the top row first: a heartbeat line
    drawn on across the screen, like Code: Veronica's, and a counter bar"""
    px = [[0] * VMU_W for _ in range(VMU_H)]
    head = i % (VMU_W + 12)
    for x in range(min(head, VMU_W)):
        k = (x * 5) % 48
        y = 12 + (-8 if k in (10, 11) else 6 if k in (12, 13) else -3 if k in (16, 17) else 0)
        px[y][x] = 1
        if x:
            y0 = [r for r in range(VMU_H) if px[r][x - 1]][0]
            for r in range(min(y, y0), max(y, y0) + 1):
                px[r][x] = 1
    for y in range(24, 32):
        for x in range(VMU_W):
            px[y][x] = 1 if x < (i // 4) % (VMU_W + 1) else 0
    out = bytearray(VMU_W * VMU_H // 8)
    for y in range(VMU_H):
        for x in range(VMU_W):
            if px[y][x]:
                out[y * 6 + x // 8] |= 0x80 >> (x & 7)
    return bytes(out)


def stats(xs):
    xs = sorted(xs)
    return "least %.1f, middle %.1f, 95 in 100 under %.1f, most %.1f ms" % (xs[0], xs[len(xs) // 2], xs[int(len(xs) * 0.95)], xs[-1])


def run(link, a, say):
    what, hello = link.ask("H")
    say("1. hello: %s" % hello.decode("ascii", "replace"))
    trips = []
    for i in range(50):
        t0 = time.perf_counter()
        link.ask("E", struct.pack("<I", i))
        trips.append((time.perf_counter() - t0) * 1000)
        time.sleep(0.02)
    say("   50 pings, there and back: %s" % stats(trips))

    say("2. cards on the VMU Pro:")
    have = []
    for gid in a.ids:
        p = "/sdcard/Dreamcast/%s/%s-1.vmu" % (gid, gid)
        n = link.size(p)
        say("   %s: %s" % (p, "none" if n is None else "%d bytes" % n))
        if n is not None:
            have.append(p)

    if have:
        p = have[0]
        t0 = time.perf_counter()
        data = link.get(p)
        secs = time.perf_counter() - t0
        say("3. fetched %s: %d bytes in %.2f s (%.0f KB a second)" % (p, len(data), secs, len(data) / 1024 / max(secs, 1e-6)))
        ok, lines = card_report(data)
        for line in lines:
            say("   " + line)
        say("   laid out as Flycast's VMU file: %s" % ("yes" if ok else "NO"))
        if a.out:
            path = os.path.join(a.out, os.path.basename(p))
            with open(path, "wb") as f:
                f.write(data)
            say("   kept as %s (a copy: the VMU Pro's own isn't touched)" % path)
    else:
        say("3. no card of these games on the VMU Pro to fetch (--ids ID,ID for others)")

    if a.card:
        card = open(a.card, "rb").read()
        ok, lines = card_report(card)
        say("4. sending %s (%d bytes) to the test folder" % (a.card, len(card)))
        for line in lines:
            say("   " + line)
        p = TEST_DIR + "/RDSTEST-1.vmu"
        t0 = time.perf_counter()
        wrote = link.put(p, card)
        secs = time.perf_counter() - t0
        say("   the VMU Pro wrote %d bytes in %.2f s (%.0f KB a second)" % (wrote, secs, wrote / 1024 / max(secs, 1e-6)))
        back = link.get(p)
        say("   fetched back: %s" % ("the same bytes" if back == card else "DIFFERENT (%d bytes)" % len(back)))
        say("   on the VMU Pro it's the card RDSTEST, channel 1: mount it and look at it in the Dreamcast's file manager")
    else:
        say("4. no --card given: nothing sent")

    say("5. VMU pictures, 60 a second for 10 seconds:")
    acks, draws = [], []
    start = time.perf_counter()
    for i in range(600):
        due = start + i / 60.0
        now = time.perf_counter()
        if due > now:
            time.sleep(due - now)
        t0 = time.perf_counter()
        _, out = link.ask("L", struct.pack("<Q", i) + picture(i))
        acks.append((time.perf_counter() - t0) * 1000)
        if len(out) == 24:
            _, t_in, t_done = struct.unpack("<QQQ", out)
            draws.append((t_done - t_in) / 1000.0)
    took = time.perf_counter() - start
    say("   600 pictures in %.1f s (%.1f a second)" % (took, 600 / took))
    say("   sent to acknowledged (the picture is on its screen by then): %s" % stats(acks))
    if draws:
        say("   of that, the VMU Pro drawing it: %s" % stats(draws))
    link.ask("C")

    say("6. pinging 4 times a second until the app stops (B on the VMU Pro). Dock it in a controller now, play, undock:")
    n, last, gaps = 0, time.perf_counter(), 0
    try:
        while True:
            t0 = time.perf_counter()
            link.ask("E", b"dock", timeout=30)
            now = time.perf_counter()
            if now - last > 1.0:
                gaps += 1
                say("   %s: no answer for %.1f s" % (time.strftime("%H:%M:%S"), now - last))
            last = now
            n += 1
            if n % 240 == 0:
                say("   %s: still answering (%d pings, %d gaps over a second, this one %.1f ms)" % (time.strftime("%H:%M:%S"), n, gaps, (now - t0) * 1000))
            time.sleep(0.25)
    except (ConnectionError, OSError, socket.timeout) as ex:
        say("   ended after %d pings, %d gaps over a second: %s" % (n, gaps, ex))


def udp_answer(port, tcp_port, say):
    """the udp probe's broadcast answered with this server's port"""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    try:
        s.bind(("0.0.0.0", port))
    except OSError as ex:
        say("(no UDP port %d here: %s)" % (port, ex))
        return
    while True:
        data, who = s.recvfrom(256)
        say("a broadcast from %s: %r, answered" % (who[0], data))
        s.sendto(b"retrods-link! %d" % tcp_port, who)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", type=int, default=37400)
    ap.add_argument("--card", help="a VMU file made by Flycast (131,072 bytes), sent to the VMU Pro's test folder")
    ap.add_argument("--ids", default=",".join(IDS), help="game IDs to look for on the VMU Pro, as it names their cards")
    ap.add_argument("--out", help="a folder for this run's report and the card fetched")
    ap.add_argument("--knock", metavar="ADDRESS", help="connect to the listen probe on the VMU Pro (port 37402) and leave")
    a = ap.parse_args()
    a.ids = [i for i in a.ids.split(",") if i]
    if a.knock:
        t0 = time.perf_counter()
        s = socket.create_connection((a.knock, 37402), timeout=10)
        print("connected to %s:37402 in %.0f ms: the VMU Pro can be connected to" % (a.knock, (time.perf_counter() - t0) * 1000))
        s.close()
        return
    log = None
    if a.out:
        os.makedirs(a.out, exist_ok=True)
        log = open(os.path.join(a.out, "report.txt"), "a")

    def say(text):
        print(text, flush=True)
        if log:
            log.write(text + "\n")
            log.flush()

    threading.Thread(target=udp_answer, args=(37401, a.port, say), daemon=True).start()
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("0.0.0.0", a.port))
    srv.listen(1)
    addrs = lan_addresses()
    say("%s: waiting on port %d. This PC's address%s: %s" % (time.strftime("%Y-%m-%d %H:%M"), a.port, "" if len(addrs) == 1 else "es", ", ".join(addrs) or "?"))
    if addrs:
        say("retrods-link.txt on the VMU Pro's SD card should hold:  %s %d" % (addrs[0], a.port))
    while True:
        sock, who = srv.accept()
        say("\n%s: the VMU Pro connected from %s" % (time.strftime("%H:%M:%S"), who[0]))
        try:
            run(Link(sock), a, say)
        except (ConnectionError, OSError, socket.timeout) as ex:
            say("the link ended: %s" % ex)
        finally:
            sock.close()
        say("waiting for the next connection (Ctrl+C to stop)")


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit(0)
