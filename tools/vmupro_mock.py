"""A stand-in for a VMU Pro on the network with RetroDS Sync open (#290):
its five messages (tools/vmupro-link/main/sync_proto.h), on the cards in a
folder standing for its SD card, one connection at a time as the app on it
serves them (sync.c: whoever connects meanwhile waits). For checks_app.py's
vmupronet, which runs src/vmupro.c and VMU Manager's thread against it.

    with vmupro_mock.VmuPro(FOLDER, write_s=0.8) as pro:
        ... the app, with pro.address in <state_dir>/vmu-sync/vmupro.txt

RetroDS connects to one fixed port, so each stand-in has a loopback address
of its own (127.x.y.z, all of them this PC): cases side by side never meet.
log: what it was asked, a line each, with the seconds since it started.
"""
import os
import random
import socket
import struct
import threading
import time

PORT = 37420          # sync_proto.h's SYNC_PORT
CARD = 131072


class VmuPro:
    def __init__(self, folder, write_s=0.0, answer_s=0.0, gone_at_write=0):
        """write_s: how long a card takes to write (the real one: 0.7 to 0.9 s, findings.md, Dec 19, 2026);
        answer_s: how long it takes to say whether it has a card; gone_at_write: the VMU Pro is switched off halfway through receiving that card (1: the first)"""
        self.folder, self.write_s, self.answer_s, self.gone_at_write = folder, write_s, answer_s, gone_at_write
        self.log, self.writes, self.t0 = [], 0, time.time()
        while True:
            self.address = "127.%d.%d.%d" % (random.randint(1, 254), random.randint(0, 255), random.randint(1, 254))
            self.listener = socket.socket()
            self.listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            try:
                self.listener.bind((self.address, PORT))
                break
            except OSError:   # (another stand-in's)
                self.listener.close()
        self.listener.listen(1)
        self.listener.settimeout(0.05)
        self.going = True
        self.thread = threading.Thread(target=self.serve, daemon=True)

    def __enter__(self):
        self.thread.start()
        return self

    def __exit__(self, *_):
        self.going = False
        self.thread.join(10)
        self.listener.close()

    def say(self, what):
        self.log.append("vmupro_mock: %.1f s: %s" % (time.time() - self.t0, what))

    def serve(self):
        while self.going:
            try:
                c, _ = self.listener.accept()
            except socket.timeout:
                continue
            c.settimeout(30)
            self.say("connected")
            try:
                with c:
                    while self.answer(c):
                        pass
                self.say("closed")
            except OSError:
                self.say("the link dropped")

    @staticmethod
    def recv(c, n):
        b = b""
        while len(b) < n:
            k = c.recv(n - len(b))
            if not k:
                raise OSError("closed")
            b += k
        return b

    def card(self, msg):
        """(the card's name, its path) from a message: the id's length, the id, the channel"""
        name = "%s-%d" % (msg[1:1 + msg[0]].decode(), msg[1 + msg[0]])
        return name, os.path.join(self.folder, "Dreamcast", name.rsplit("-", 1)[0], name + ".vmu")

    def answer(self, c):
        """one message; False once this connection is over"""
        head = self.recv(c, 5)
        what, n = chr(head[0]), struct.unpack("<I", head[1:])[0]
        if what == "P" and self.writes + 1 == self.gone_at_write:
            self.recv(c, n // 2)
            self.say("switched off")
            self.going = False
            return False
        msg = self.recv(c, n)
        out = b""
        if what == "H":
            out = b"retrods-sync 1 (stand-in)"
        elif what == "S":
            path = self.card(msg)[1]
            time.sleep(self.answer_s)
            out = struct.pack("<I", os.path.getsize(path) if os.path.exists(path) else 0xFFFFFFFF)
        elif what == "G":
            name, path = self.card(msg)
            if os.path.exists(path):
                with open(path, "rb") as f:
                    out = f.read()
                self.say("sent " + name)
        elif what == "P":
            name, path = self.card(msg)
            time.sleep(self.write_s)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as f:
                f.write(msg[-CARD:])
            self.writes += 1
            self.say("wrote " + name)
            out = struct.pack("<I", 0)
        c.sendall(what.lower().encode() + struct.pack("<I", len(out)) + out)
        return what != "B"
