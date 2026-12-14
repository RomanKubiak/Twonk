#!/usr/bin/env python3
"""Send one OSC message: osc_send.py HOST:PORT /path [f:1.0 | s:text | i:3]..."""
import socket, struct, sys

def pad(b): return b + b"\0" * (4 - len(b) % 4)

host, port = sys.argv[1].split(":")
tags, data = ",", b""
for a in sys.argv[3:]:
    t, v = a.split(":", 1)
    tags += t
    data += struct.pack(">f", float(v)) if t == "f" else struct.pack(">i", int(v)) if t == "i" else pad(v.encode())
socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(pad(sys.argv[2].encode()) + pad(tags.encode()) + data, (host, int(port)))
