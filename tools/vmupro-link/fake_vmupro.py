#!/usr/bin/env python3
"""A stand-in for the VMU Pro's app (main/link.c), to try server.py with no
device: the same messages, files under a folder here standing for /sdcard.

    tools/vmupro-link/fake_vmupro.py FOLDER [ADDRESS] [PORT] [--pings N]
"""
import os
import socket
import struct
import sys
import time

root = sys.argv[1]
host = sys.argv[2] if len(sys.argv) > 2 and not sys.argv[2].startswith("--") else "127.0.0.1"
port = int(sys.argv[3]) if len(sys.argv) > 3 and not sys.argv[3].startswith("--") else 37400
stop_after = int(sys.argv[sys.argv.index("--pings") + 1]) if "--pings" in sys.argv else 0
s = socket.create_connection((host, port))
t0 = time.perf_counter()


def recv(n):
    b = b""
    while len(b) < n:
        p = s.recv(n - len(b))
        if not p:
            sys.exit(0)
        b += p
    return b


def reply(what, data=b""):
    s.sendall(what.encode() + struct.pack("<I", len(data)) + data)


def local(msg):
    n = msg[0]
    return os.path.join(root, msg[1:1 + n].decode().replace("/sdcard/", "", 1)), msg[1 + n:], msg[1:1 + n].decode()


docks = 0
while True:
    head = recv(5)
    n = struct.unpack("<I", head[1:])[0]
    msg = recv(n) if n else b""
    us = int((time.perf_counter() - t0) * 1e6)
    c = chr(head[0])
    if c == "H":
        reply("h", b"fake VMU Pro")
    elif c == "E":
        reply("e", struct.pack("<Q", us) + msg[:64])
        if msg == b"dock":
            docks += 1
            if stop_after and docks >= stop_after:
                sys.exit(0)
    elif c == "S":
        p, _, _ = local(msg)
        reply("s", struct.pack("<I", os.path.getsize(p) if os.path.isfile(p) else 0xFFFFFFFF))
    elif c == "G":
        p, _, _ = local(msg)
        reply("g", open(p, "rb").read() if os.path.isfile(p) else b"")
    elif c == "P":
        p, data, name = local(msg)
        if name.startswith("/sdcard/Dreamcast/RDSTEST/") and ".." not in name:
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, "wb").write(data)
            reply("p", struct.pack("<I", len(data)))
        else:
            reply("p", struct.pack("<I", 0))
    elif c == "L":
        time.sleep(0.004)
        reply("l", msg[:8] + struct.pack("<QQ", us, us + 4000) if n == 200 else b"")
    elif c == "C":
        reply("c")
    elif c == "B":
        reply("b")
        sys.exit(0)
    else:
        reply("?")
