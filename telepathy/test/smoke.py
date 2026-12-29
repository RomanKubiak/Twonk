#!/usr/bin/env python3
"""A peer that joins a telepathy session, to see one working end to end.

    smoke.py USER PASSWORD [--host H] [--port P] [--upload FILE] [--seconds N]

It logs in, measures the clock offset, says what the session holds, uploads a loop when given one
(offer, the bytes, done) and fetches back the newest loop there is, checking that what came back
hashes to the id it was asked for. With --seconds it then listens for a while and prints what it is
told, which is how to watch another peer's tempo and loops arrive.
"""
import argparse
import hashlib
import hmac
import json
import socket
import struct
import sys
import time

HEADER = 5


def frame(kind, payload):
    return kind + struct.pack("<I", len(payload)) + payload


class Peer:
    def __init__(self, host, port):
        self.sock = socket.create_connection((host, port))
        self.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.buf = bytearray()
        self.offset = 0.0

    def send_json(self, msg):
        self.sock.sendall(frame(b"J", json.dumps(msg).encode()))

    def send_blob(self, request, data):
        self.sock.sendall(frame(b"B", struct.pack("<I", request) + data))

    def take(self):
        """The next frame as (kind, payload); None when the server goes."""
        while True:
            if len(self.buf) >= HEADER:
                n = struct.unpack("<I", self.buf[1:5])[0]
                if len(self.buf) >= HEADER + n:
                    kind = bytes(self.buf[:1])
                    payload = bytes(self.buf[HEADER:HEADER + n])
                    del self.buf[:HEADER + n]
                    return kind, payload
            more = self.sock.recv(65536)
            if not more:
                return None
            self.buf.extend(more)

    def control(self):
        """The next control message, skipping blobs (they are read where they are wanted)."""
        while True:
            got = self.take()
            if got is None:
                return None
            if got[0] == b"J":
                return json.loads(got[1])

    def login(self, user, password):
        m = self.control()
        assert m["t"] == "challenge", m
        key = hashlib.pbkdf2_hmac("sha256", password.encode(), ("telepathy:" + user).encode(), m["iterations"])
        proof = hmac.new(key, bytes.fromhex(m["nonce"]), hashlib.sha256).hexdigest()
        self.send_json({"t": "hello", "user": user, "proof": proof, "client": "smoke.py", "version": m["version"]})
        m = self.control()
        if m["t"] != "welcome":
            sys.exit("login refused: %s" % m.get("message", m))
        return m

    def sync_clock(self, rounds=8):
        """The offset from our clock to the server's, from the roundtrip with the smallest delay."""
        best = None
        for _ in range(rounds):
            t0 = time.monotonic()
            self.send_json({"t": "ping", "c": t0})
            while True:
                m = self.control()
                if m is None:
                    return
                if m["t"] == "pong":
                    break
            t3 = time.monotonic()
            rtt = (t3 - t0) - (m["s"] - m["r"])          # our wait, less the server's own delay
            offset = ((m["r"] - t0) + (m["s"] - t3)) / 2
            if best is None or rtt < best[0]:
                best = (rtt, offset)
            time.sleep(0.05)
        self.offset = best[1]
        return best

    def upload(self, data, meta):
        """Sends a loop; (its id, whether the session already held those bytes)."""
        loop_id = hashlib.sha256(data).hexdigest()
        self.send_json({"t": "offer", "id": loop_id, "bytes": len(data), "meta": meta})
        m = self.control()
        if m["t"] == "have":
            return loop_id, True       # nothing to send, and nothing more to wait for
        assert m["t"] == "want", m
        at = m["offset"]
        while at < len(data):
            piece = data[at:at + 64 * 1024]
            self.send_blob(0, piece)
            at += len(piece)
        self.send_json({"t": "done", "id": loop_id})
        return loop_id, False

    def fetch(self, loop_id):
        self.send_json({"t": "fetch", "id": loop_id, "offset": 0, "request": 1})
        got = bytearray()
        want = None
        while True:
            item = self.take()
            if item is None:
                return None
            kind, payload = item
            if kind == b"B":
                got.extend(payload[4:])
                continue
            m = json.loads(payload)
            if m["t"] == "blob":
                want = m["bytes"]
            elif m["t"] == "end":
                break
            elif m["t"] == "error":
                sys.exit("fetch refused: %s" % m.get("message"))
        if want is not None and len(got) != want:
            sys.exit("fetch gave %d bytes, not the %d it promised" % (len(got), want))
        return bytes(got)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("user")
    ap.add_argument("password")
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=7700)
    ap.add_argument("--upload", help="a file to send as this peer's loop")
    ap.add_argument("--seconds", type=float, default=0.0, help="listen this long afterwards")
    a = ap.parse_args()

    p = Peer(a.host, a.port)
    welcome = p.login(a.user, a.password)
    print("joined as %s, %s" % (welcome["you"], "leading" if welcome["leader"] else "following"))
    print("   peers: %s" % ", ".join(x["user"] for x in welcome["peers"]))

    loops = p.control()
    assert loops["t"] == "loops", loops
    print("   the session holds %d loop(s)" % len(loops["loops"]))
    for l in loops["loops"]:
        print("     %s  %s  %d bars at %g bpm  %d bytes" % (l["id"][:12], l["user"], l["bars"], l["bpm"], l["bytes"]))

    rtt, offset = p.sync_clock()
    print("   clock: roundtrip %.1f ms, offset %+.3f s" % (rtt * 1000, offset))

    newest = loops["loops"][0]["id"] if loops["loops"] else None
    if a.upload:
        with open(a.upload, "rb") as f:
            data = f.read()
        print("   uploading %s (%d bytes)" % (a.upload, len(data)))
        newest, had = p.upload(data, {"codec": "flac", "bars": 4, "bpm": 125.0, "rate": 48000,
                                      "frames": 48000 * 8, "beatsPerBar": 4, "tick": 0.0})
        if had:
            print("   the session already held those bytes: nothing sent")
        else:
            m = p.control()
            if m["t"] == "error":
                sys.exit("upload refused: %s" % m.get("message"))
            print("   stored as %s" % m["id"][:12])

    if newest:
        print("   fetching %s" % newest[:12])
        back = p.fetch(newest)
        ok = hashlib.sha256(back).hexdigest() == newest
        print("   got %d bytes, hash %s" % (len(back), "matches" if ok else "DOES NOT MATCH"))
        if not ok:
            sys.exit(1)

    if a.seconds > 0:
        print("   listening for %g s" % a.seconds)
        p.sock.settimeout(0.5)
        end = time.monotonic() + a.seconds
        while time.monotonic() < end:
            try:
                m = p.control()
            except socket.timeout:
                continue
            if m is None:
                break
            print("   < %s" % m)
    print("done")


if __name__ == "__main__":
    main()
