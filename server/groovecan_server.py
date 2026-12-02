#!/usr/bin/env python3
"""The groovecan loop server: logins, the shared transport, and the loops the cores upload.

    groovecan_server.py adduser NAME          add a user (asks for the password) or change one
    groovecan_server.py deluser NAME
    groovecan_server.py serve [--config F]    run it (default config: groovecan-server.json here)

Protocol (lines of JSON over TCP, see core/include/NetClient.hpp):

  server -> {"type":"challenge","nonce":hex,"iterations":N}
  core   -> {"type":"hello","user":U,"proof":hex(HMAC(PBKDF2(password,"groovecan:"+U,N), nonce))}
  server -> {"type":"welcome","leader":bool,"leaderName":U,"users":[...]}   or {"type":"error",...}

  ping {t0} -> pong {t0, ts}                       the server's monotonic clock, for the offset
  line {playing,bpm,tick,at}                       from the leader: tick heard at server time at;
                                                   kept, and sent on to everyone else
  roles {leader,leaderName,users}                  whenever someone comes or goes
  upload {id,name,bytes,meta}, then chunk {id,bytes} + that many raw bytes, ..., end {id}
                                                -> stored {file}; the others get loop {user,file,meta}

The first user logged in leads the sync (tempo, start, stop); when they go, the next one does.
Only the derived key of each password is kept (PBKDF2-SHA256), never the password.
Standard library only: Python 3.8 or newer.
"""

import argparse
import asyncio
import datetime
import getpass
import hashlib
import hmac
import json
import os
import re
import secrets
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_CONFIG = os.path.join(HERE, "groovecan-server.json")
DEFAULTS = {"listen": "0.0.0.0", "port": 7700, "storage": os.path.join(HERE, "uploads"), "iterations": 20000, "users": {}}
MAX_UPLOAD = 512 * 1024 * 1024


def load_config(path):
    cfg = dict(DEFAULTS)
    if os.path.exists(path):
        with open(path) as f:
            cfg.update(json.load(f))
    return cfg


def save_config(path, cfg):
    tmp = path + ".tmp"
    with open(tmp, "w") as f:
        json.dump(cfg, f, indent=2)
    os.replace(tmp, path)
    os.chmod(path, 0o600)


def derive(password, user, iterations):
    return hashlib.pbkdf2_hmac("sha256", password.encode(), ("groovecan:" + user).encode(), iterations)


def safe(text):
    return re.sub(r"[^A-Za-z0-9._-]+", "_", text)[:80] or "x"


class Client:
    def __init__(self, server, reader, writer):
        self.server, self.reader, self.writer = server, reader, writer
        self.user = None
        self.joined = 0.0
        self.uploads = {}   # id -> {"file", "path", "bytes", "got", "name", "meta"}
        self.peer = writer.get_extra_info("peername")

    def send(self, msg):
        try:
            self.writer.write((json.dumps(msg) + "\n").encode())
        except Exception:
            pass


class Server:
    def __init__(self, cfg):
        self.cfg = cfg
        self.clients = []    # logged in, oldest first: the first leads
        self.line = None     # the leader's last line

    def leader(self):
        return self.clients[0] if self.clients else None

    def roles(self):
        lead = self.leader()
        users = [c.user for c in self.clients]
        for c in self.clients:
            c.send({"type": "roles", "leader": c is lead, "leaderName": lead.user if lead else "", "users": users})

    def log(self, *what):
        print(datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S"), *what, flush=True)

    async def handle(self, reader, writer):
        c = Client(self, reader, writer)
        try:
            if await self.login(c):
                await self.serve(c)
        except (asyncio.IncompleteReadError, ConnectionError, asyncio.LimitOverrunError, ValueError) as e:
            self.log("dropped", c.user or c.peer, type(e).__name__)
        finally:
            for u in c.uploads.values():
                try:
                    u["fh"].close()
                    os.remove(u["path"])
                except Exception:
                    pass
            if c in self.clients:
                was_leader = c is self.leader()
                self.clients.remove(c)
                self.log("left", c.user)
                if was_leader:
                    self.line = None   # the new leader's line is the one that counts
                self.roles()
            try:
                writer.close()
            except Exception:
                pass

    async def login(self, c):
        nonce = secrets.token_bytes(16)
        iterations = int(self.cfg["iterations"])
        c.send({"type": "challenge", "nonce": nonce.hex(), "iterations": iterations})
        await c.writer.drain()
        raw = await asyncio.wait_for(c.reader.readline(), timeout=15)
        msg = json.loads(raw or b"{}")
        user = str(msg.get("user", ""))
        entry = self.cfg["users"].get(user)
        # an unknown user costs the same as a known one, and gets the same answer
        key = bytes.fromhex(entry["key"]) if entry else derive(secrets.token_hex(8), user or "x", iterations)
        want = hmac.new(key, nonce, hashlib.sha256).hexdigest()
        if not entry or not hmac.compare_digest(want, str(msg.get("proof", ""))):
            self.log("bad login", user, c.peer)
            c.send({"type": "error", "message": "wrong user name or password"})
            await c.writer.drain()
            return False
        c.user = user
        c.joined = time.monotonic()
        self.clients.append(c)
        lead = self.leader()
        self.log("joined", user, c.peer, "(leads)" if lead is c else "(follows %s)" % lead.user)
        c.send({"type": "welcome", "leader": lead is c, "leaderName": lead.user, "users": [x.user for x in self.clients]})
        if self.line and lead is not c:
            c.send(self.line)
        self.roles()
        return True

    async def serve(self, c):
        while True:
            raw = await c.reader.readline()
            if not raw:
                return
            msg = json.loads(raw)
            kind = msg.get("type")
            if kind == "ping":
                c.send({"type": "pong", "t0": msg.get("t0", 0), "ts": time.monotonic()})
            elif kind == "line":
                if c is not self.leader():
                    continue   # only the leader moves the transport
                self.line = {"type": "line", "playing": bool(msg.get("playing")), "bpm": float(msg.get("bpm", 120)),
                             "tick": float(msg.get("tick", 0)), "at": float(msg.get("at", 0))}
                for other in self.clients:
                    if other is not c:
                        other.send(self.line)
            elif kind == "upload":
                self.begin_upload(c, msg)
            elif kind == "chunk":
                n = int(msg.get("bytes", 0))
                data = await c.reader.readexactly(n) if n > 0 else b""
                u = c.uploads.get(msg.get("id"))
                if u is not None:
                    u["got"] += len(data)
                    if u["got"] > u["bytes"]:
                        raise ValueError("upload larger than announced")
                    u["fh"].write(data)
            elif kind == "end":
                self.end_upload(c, msg.get("id"))
            await c.writer.drain()

    def begin_upload(self, c, msg):
        size = int(msg.get("bytes", 0))
        if size <= 0 or size > MAX_UPLOAD:
            c.send({"type": "error", "message": "upload too large"})
            return
        meta = msg.get("meta") if isinstance(msg.get("meta"), dict) else {}
        folder = os.path.join(self.cfg["storage"], safe(c.user))
        os.makedirs(folder, exist_ok=True)
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        bpm = meta.get("bpm")
        bars = meta.get("bars")
        base = stamp + ("_%sbpm" % format(float(bpm), "g") if bpm else "") + ("_%sbars" % bars if bars else "")
        if msg.get("name"):
            base += "_" + safe(str(msg["name"]))
        path = os.path.join(folder, base + ".flac.part")
        c.uploads[msg.get("id")] = {"path": path, "file": os.path.join(safe(c.user), base + ".flac"), "bytes": size, "got": 0,
                                    "meta": meta, "fh": open(path, "wb")}

    def end_upload(self, c, uid):
        u = c.uploads.pop(uid, None)
        if u is None:
            return
        u["fh"].close()
        if u["got"] != u["bytes"]:
            os.remove(u["path"])
            c.send({"type": "error", "message": "upload incomplete"})
            return
        final = u["path"][:-len(".part")]
        os.replace(u["path"], final)
        meta = dict(u["meta"], user=c.user, bytes=u["bytes"], stored=datetime.datetime.now().isoformat(timespec="seconds"))
        with open(final[:-len(".flac")] + ".json", "w") as f:
            json.dump(meta, f, indent=2)
        self.log("stored", u["file"], u["bytes"], "bytes")
        c.send({"type": "stored", "file": u["file"], "bytes": u["bytes"]})
        for other in self.clients:
            if other is not c:
                other.send({"type": "loop", "user": c.user, "file": u["file"], "meta": meta})


async def serve(cfg):
    server = Server(cfg)
    os.makedirs(cfg["storage"], exist_ok=True)
    srv = await asyncio.start_server(server.handle, cfg["listen"], int(cfg["port"]), limit=1 << 20)
    server.log("listening on %s:%s, %d user(s), loops into %s" % (cfg["listen"], cfg["port"], len(cfg["users"]), cfg["storage"]))
    async with srv:
        await srv.serve_forever()


def main():
    ap = argparse.ArgumentParser(description="The groovecan loop server.")
    ap.add_argument("--config", default=DEFAULT_CONFIG)
    sub = ap.add_subparsers(dest="cmd")
    sub.add_parser("serve")
    a = sub.add_parser("adduser")
    a.add_argument("name")
    a.add_argument("--password", help="(asked for if left out)")
    d = sub.add_parser("deluser")
    d.add_argument("name")
    args = ap.parse_args()
    cfg = load_config(args.config)
    if args.cmd == "adduser":
        pw = args.password or getpass.getpass("password for %s: " % args.name)
        if not pw:
            sys.exit("an empty password is not one")
        cfg["users"][args.name] = {"key": derive(pw, args.name, int(cfg["iterations"])).hex()}
        save_config(args.config, cfg)
        print("user %s saved in %s" % (args.name, args.config))
    elif args.cmd == "deluser":
        cfg["users"].pop(args.name, None)
        save_config(args.config, cfg)
    else:
        if not cfg["users"]:
            sys.exit("no users yet: groovecan_server.py adduser NAME")
        try:
            asyncio.run(serve(cfg))
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
