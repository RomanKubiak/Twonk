#!/usr/bin/env python3
"""A stand-in for the visualizer (eyes/c2), for looking at the VJ page without one:

    TWONK_OSC_TARGET=127.0.0.1:9000 python3 tools/fake_c2.py <shader dir> build/host/twonk ...

It answers /c2/list with the shaders of the directory and their "@param" lines, as the C2 does
(scripture/eyes/c2.md), runs the program after it and ends with it.
"""
import glob
import os
import re
import socket
import struct
import subprocess
import sys
import threading

PARAM = re.compile(r"uniform\s+float\s+(\w+)\s*;\s*//\s*@param\s+(\S+)\s+(\S+)\s+(\S+)\s+(.*\S)")


def pad(b):
    """An OSC string: ended by a zero, filled up to four bytes."""
    return b + b"\0" * (4 - len(b) % 4)


def message(path, types="", *args):
    """One OSC message."""
    out = pad(path.encode()) + pad(("," + types).encode())
    for t, a in zip(types, args):
        out += pad(a.encode()) if t == "s" else struct.pack(">i" if t == "i" else ">f", a)
    return out


def serve(sock, folder):
    """Answer until the process ends."""
    shaders = []
    for f in sorted(glob.glob(os.path.join(folder, "*.frag"))):
        with open(f, encoding="utf-8", errors="replace") as text:
            shaders.append((os.path.basename(f), PARAM.findall(text.read())))
    names = [n for n, _ in shaders]
    current = names[0] if names else ""
    while True:
        data, peer = sock.recvfrom(2048)
        path = data.split(b"\0", 1)[0].decode(errors="replace")
        if path == "/c2/list":
            sock.sendto(message("/c2/begin", "ii", len(shaders), names.index(current) if names else -1), peer)
            for i, (name, params) in enumerate(shaders):
                sock.sendto(message("/c2/item", "isif", i, name, len(params), 0.0), peer)
                for p, (uniform, low, high, default, label) in enumerate(params):
                    sock.sendto(message("/c2/param", "iisfffs", i, p, uniform, float(low), float(high), float(default), label), peer)
            sock.sendto(message("/c2/size", "ii", 1280, 720), peer)
            sock.sendto(message("/c2/end", "i", len(shaders)), peer)
        elif path == "/c2/shader":
            wanted = data[16:].split(b",s\0\0", 1)[-1].split(b"\0", 1)[0].decode(errors="replace")
            current = wanted if wanted in names else current
            sock.sendto(message("/c2/current", "s", current), peer)


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    udp.bind(("127.0.0.1", int(os.environ.get("TWONK_OSC_TARGET", ":9000").rsplit(":", 1)[1])))
    threading.Thread(target=serve, args=(udp, sys.argv[1]), daemon=True).start()
    sys.exit(subprocess.call(sys.argv[2:]))
