#!/usr/bin/env python3
"""A test core for the loop server: logs in, and leads (PLAY at a tempo, then STOP), stops the
others (waits for one to join, then STOP), or follows (prints the lines and loops it is sent).

    test_client.py USER PASSWORD lead [--bpm 125] [--seconds 20] [--host H] [--port P]
    test_client.py USER PASSWORD stop [--seconds 20]
    test_client.py USER PASSWORD follow [--seconds 20]

Run it on the server's machine when leading: its monotonic clock is the server's.
"""
import argparse
import hashlib
import hmac
import json
import socket
import time


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("user")
    ap.add_argument("password")
    ap.add_argument("mode", choices=["lead", "stop", "follow"])
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=7700)
    ap.add_argument("--bpm", type=float, default=125.0)
    ap.add_argument("--seconds", type=float, default=20.0)
    a = ap.parse_args()
    s = socket.create_connection((a.host, a.port))
    buf = bytearray()

    def send(m):
        s.sendall((json.dumps(m) + "\n").encode())

    def recv():   # one line; socket.timeout if none comes in time
        while b"\n" not in buf:
            data = s.recv(65536)
            if not data:
                return None
            buf.extend(data)
        i = buf.index(b"\n")
        line = bytes(buf[:i])
        del buf[:i + 1]
        return json.loads(line)

    ch = recv()
    key = hashlib.pbkdf2_hmac("sha256", a.password.encode(), ("groovecan:" + a.user).encode(), ch["iterations"])
    send({"type": "hello", "user": a.user, "proof": hmac.new(key, bytes.fromhex(ch["nonce"]), hashlib.sha256).hexdigest()})
    print("<", recv(), flush=True)
    s.settimeout(0.25)
    end = time.monotonic() + a.seconds
    start = time.monotonic() + 0.5
    last_sent = 0.0
    others = False
    while time.monotonic() < end:
        now = time.monotonic()
        if a.mode == "lead" and now - last_sent >= 1.0:
            send({"type": "line", "playing": True, "bpm": a.bpm, "tick": 0.0, "at": start})
            last_sent = now
        if a.mode == "stop" and others and now - last_sent >= 1.0:
            send({"type": "line", "playing": False, "bpm": a.bpm, "tick": 0.0, "at": now})
            last_sent = now
        try:
            m = recv()
        except socket.timeout:
            continue
        if m is None:
            break
        print("<", m, flush=True)
        if m.get("type") == "roles" and len(m.get("users", [])) > 1:
            others = True
    if a.mode == "lead":
        send({"type": "line", "playing": False, "bpm": a.bpm, "tick": 0.0, "at": time.monotonic()})
        time.sleep(0.5)
    s.close()


if __name__ == "__main__":
    main()
