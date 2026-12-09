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

  broadcast {url,video,vkbps,akbps,encoder}      stream the session: every core is asked for its sound
                                                -> each core: feed {token,port,video} (the one who asked: its picture too)
  broadcast-stop                                -> each core: feed-stop
  server -> everyone, once a second while live: broadcast {live,by,message,fps,kbps,speed,seconds,feeds}

Live streams, encoded here (ffmpeg: NVENC or x264, AAC, RTMP(S) / SRT, or Opus to Icecast) on a
second port (relay_port, 7710; see core/include/Streamer.hpp for the packets): a core sends its
sound (48 kHz s16 stereo) and the grabber's frames (the Pi's H.264 at a LAN bitrate, decoded
here, or YUYV as they came), each packet stamped with
the server time it was made. A connection with a url in its header is a stream of its own (from
the addresses in relay_allow); one with a token feeds the session broadcast, where the sound of
every core is mixed at its stamps, DELAY behind real time. ffmpeg is started again if it stops.

The first user logged in leads the sync (tempo, start, stop); when they go, the next one does.
Only the derived key of each password is kept (PBKDF2-SHA256), never the password.
Standard library only: Python 3.8 or newer (and ffmpeg for the streams).
"""

import argparse
import array
import asyncio
import collections
import datetime
import fcntl
import getpass
import hashlib
import hmac
import ipaddress
import json
import os
import queue
import re
import secrets
import signal
import struct
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_CONFIG = os.path.join(HERE, "groovecan-server.json")
DEFAULTS = {"listen": "0.0.0.0", "port": 7700, "storage": os.path.join(HERE, "uploads"), "iterations": 20000, "users": {},
            "relay_port": 7710, "relay_allow": ["192.168.41.0/24", "10.55.0.0/24", "127.0.0.0/8"]}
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


# --- live streams ------------------------------------------------------------------------------

RATE = 48000            # the sound, as every core sends it: s16 stereo
FPS = 25
DELAY = 0.6             # the mix runs this far behind the server clock: the feeds' network, their jitter
TICK = 0.02


def ffmpeg_status(line, status):
    """frame=.. fps=.. bitrate=..kbits/s speed=..x into status; anything else is a message."""
    if line.startswith("frame=") or line.startswith("size="):
        for key, name in (("fps", "fps="), ("kbps", "bitrate="), ("speed", "speed=")):
            m = re.search(re.escape(name) + r"\s*([0-9.]+)", line)
            if m:
                status[key] = float(m.group(1))
        status["message"] = "live"
    elif line.strip():
        status["message"] = line.strip()[:200]


class Encoder:
    """One ffmpeg: raw YUYV and s16 PCM in through two pipes (written by threads), the stream out."""

    def __init__(self, opts, size, log):
        self.status = {"fps": 0.0, "kbps": 0.0, "speed": 0.0, "message": "starting ffmpeg"}
        self.log = log
        url = opts["url"]
        video = size is not None
        pipes = []
        args = ["ffmpeg", "-hide_banner", "-loglevel", "warning", "-stats", "-nostdin", "-y"]
        if video:
            vr, vw = os.pipe()
            pipes.append(vr)
            w, h = size
            args += ["-thread_queue_size", "64", "-f", "rawvideo", "-pix_fmt", "yuyv422", "-s", "%dx%d" % (w, h), "-framerate", str(FPS), "-i", "pipe:%d" % vr]
        ar, aw = os.pipe()
        pipes.append(ar)
        args += ["-thread_queue_size", "1024", "-f", "s16le", "-ar", str(RATE), "-ch_layout", "stereo", "-i", "pipe:%d" % ar]
        ak = "%dk" % int(opts.get("akbps", 160))
        if video:
            # the composite picture is 4:3 whatever its pixels; into 1280 x 720, pillarboxed
            dar = 4.0 / 3.0 if (w, h) in ((720, 576), (720, 480), (640, 480)) else w / float(h)
            sw, sh = int(round(720 * dar / 2)) * 2, 720
            if sw > 1280:
                sw, sh = 1280, int(round(1280 / dar / 2)) * 2
            vk = int(opts.get("vkbps", 2500))
            args += ["-map", "0:v", "-map", "1:a", "-vf", "scale=%d:%d,setsar=1,pad=1280:720:(ow-iw)/2:(oh-ih)/2,format=yuv420p" % (sw, sh)]
            if opts.get("encoder", "gpu") == "gpu":
                args += ["-c:v", "h264_nvenc", "-preset", "p5", "-tune", "hq", "-rc", "cbr"]
            else:
                args += ["-c:v", "libx264", "-preset", "faster"]
            args += ["-b:v", "%dk" % vk, "-maxrate", "%dk" % vk, "-bufsize", "%dk" % (vk * 2), "-g", str(2 * FPS),
                     "-c:a", "aac", "-b:a", ak, "-ar", str(RATE), "-f", "mpegts" if url.startswith("srt://") else "flv", url]
        else:
            args += ["-c:a", "libopus", "-b:a", ak, "-ar", str(RATE), "-f", "ogg", "-content_type", "audio/ogg", url]
        self.shown = " ".join(a if a != url else "<target>" for a in args)
        self.proc = subprocess.Popen(args, pass_fds=pipes, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        for fd in pipes:
            os.close(fd)
        self.queues = []
        self.threads = []
        for fd, depth in ([(vw, 2 * FPS)] if video else []) + [(aw, 400)]:
            try:
                fcntl.fcntl(fd, 1031, 1 << 20)   # F_SETPIPE_SZ: a frame and more in the pipe
            except OSError:
                pass
            q = queue.Queue(maxsize=depth)
            self.queues.append(q)
            t = threading.Thread(target=self.writer, args=(fd, q), daemon=True)
            t.start()
            self.threads.append(t)
        self.video_q = self.queues[0] if video else None
        self.audio_q = self.queues[-1]
        threading.Thread(target=self.reader, daemon=True).start()

    def writer(self, fd, q):
        try:
            while True:
                data = q.get()
                if data is None:
                    break
                view = memoryview(data)
                while view:
                    view = view[os.write(fd, view):]
        except OSError:
            pass
        finally:
            os.close(fd)

    def reader(self):
        line = b""
        while True:
            ch = self.proc.stderr.read1(4096)
            if not ch:
                break
            line += ch
            parts = line.replace(b"\r", b"\n").split(b"\n")
            line = parts.pop()
            for p in parts:
                if p.strip():
                    ffmpeg_status(p.decode(errors="replace"), self.status)

    def put(self, q, data):
        if q is None:
            return
        try:
            q.put_nowait(data)
        except queue.Full:
            self.status["message"] = "ffmpeg falls behind: dropping"

    def alive(self):
        return self.proc.poll() is None

    def stop(self):
        for q in self.queues:
            try:
                q.put_nowait(None)
            except queue.Full:
                try:
                    q.get_nowait()
                    q.put_nowait(None)
                except Exception:
                    pass
        if self.alive():
            try:
                self.proc.send_signal(signal.SIGINT)   # ends the stream cleanly
                self.proc.wait(timeout=5)
            except Exception:
                self.proc.kill()


class Decoder:
    """A feed's H.264 back into YUYV pictures (ffmpeg, a thread each way); each picture gets the
    stamp its packet came with - in order, the Pi's encoder makes no B-frames."""

    def __init__(self, feed, width, height):
        self.feed, self.bytes = feed, width * height * 2
        self.pending = collections.deque()
        self.proc = subprocess.Popen(["ffmpeg", "-hide_banner", "-loglevel", "error", "-threads", "1", "-flags", "low_delay", "-f", "h264", "-i", "pipe:0",
                                      "-f", "rawvideo", "-pix_fmt", "yuyv422", "pipe:1"],
                                     stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        self.q = queue.Queue(maxsize=4 * FPS)
        threading.Thread(target=self.writer, daemon=True).start()
        threading.Thread(target=self.reader, daemon=True).start()

    def put(self, stamp, data):
        try:
            self.q.put_nowait(data)
            self.pending.append(stamp if stamp >= 0 else time.monotonic())
            while len(self.pending) > 4 * FPS:
                self.pending.popleft()
        except queue.Full:
            pass

    def writer(self):
        try:
            while True:
                data = self.q.get()
                if data is None:
                    break
                self.proc.stdin.write(data)
                self.proc.stdin.flush()
        except (OSError, ValueError):
            pass
        finally:
            try:
                self.proc.stdin.close()
            except Exception:
                pass

    def reader(self):
        frames = self.feed.frames
        while True:
            picture = self.proc.stdout.read(self.bytes)
            if not picture or len(picture) < self.bytes:
                break
            stamp = self.pending.popleft() if self.pending else time.monotonic()
            frames.append((stamp, picture))
            while len(frames) > 3 * FPS:
                frames.popleft()

    def stop(self):
        try:
            self.q.put_nowait(None)
        except queue.Full:
            self.proc.kill()
        try:
            self.proc.wait(timeout=2)
        except Exception:
            self.proc.kill()


class Feed:
    """One core's sound (placed at its stamps) and pictures, waiting to be mixed."""

    def __init__(self, name):
        self.name = name
        self.start = None              # the frame (48 kHz, from the broadcast's epoch) of audio[0]
        self.audio = bytearray()
        self.frames = collections.deque()   # (server time, YUYV)
        self.size = None               # the picture's (w, h), if it sends one
        self.decoder = None            # its H.264 into pictures (else they come as YUYV)

    def put_audio(self, at, pcm, slack):
        if self.start is None:
            self.start, self.audio = at, bytearray(pcm)
            return
        end = self.start + len(self.audio) // 4
        if abs(at - end) <= slack:      # on from where it was: the usual case
            self.audio += pcm
        elif at > end:                  # a gap: silence
            self.audio += bytes((at - end) * 4)
            self.audio += pcm
        elif at <= self.start:
            self.start, self.audio = at, bytearray(pcm)
        else:                           # back in time: from there again
            del self.audio[(at - self.start) * 4:]
            self.audio += pcm
        excess = len(self.audio) // 4 - 10 * RATE
        if excess > 0:
            del self.audio[:excess * 4]
            self.start += excess

    def take(self, pos, n):
        """Frames pos .. pos + n (silence where there are none); what is before them is let go."""
        out = bytearray(n * 4)
        if self.start is None:
            return out
        off = pos - self.start
        have = len(self.audio) // 4
        a0, a1 = max(0, off), min(have, off + n)
        if a1 > a0:
            out[(a0 - off) * 4:(a1 - off) * 4] = self.audio[a0 * 4:a1 * 4]
        drop = min(have, max(0, off + n))
        if drop:
            del self.audio[:drop * 4]
            self.start += drop
        return out


def mix(buffers):
    if len(buffers) == 1:
        return bytes(buffers[0])
    tracks = [array.array("h", bytes(b)) for b in buffers]
    return array.array("h", [max(-32768, min(32767, sum(v))) for v in zip(*tracks)]).tobytes()


class Broadcast:
    """A live stream: the feeds' sound mixed and their picture, on the server's clock, into an Encoder."""

    def __init__(self, server, opts, by, video, notify):
        self.server, self.opts, self.by = server, opts, by
        self.video = video             # wants a picture
        self.notify = notify           # fn(dict): the status, once a second
        self.feeds = []
        self.epoch = time.monotonic()
        self.pos = 0                   # the next audio frame out
        self.frame = 0                 # the next video frame out
        self.size = None
        self.black = None
        self.last = None
        self.encoder = None
        self.next_start = self.epoch + (3.0 if video else 0.0)   # time for the picture's feed to come
        self.stopping = False
        self.message = "starting"
        self.task = asyncio.get_running_loop().create_task(self.run())

    def index(self, stamp, nbytes):
        """The audio frame a packet starts at: its stamp, or (none) its arrival less its length."""
        if stamp < 0:
            stamp = time.monotonic() - nbytes / 4.0 / RATE
        return int(round((stamp - self.epoch) * RATE))

    def put_audio(self, feed, stamp, pcm):
        feed.put_audio(self.index(stamp, len(pcm)), pcm, 240 if stamp >= 0 else RATE // 4)

    def put_video(self, feed, stamp, frame):
        if feed.size is None:
            return
        if feed.decoder:
            feed.decoder.put(stamp, frame)
            return
        feed.frames.append((stamp if stamp >= 0 else time.monotonic(), frame))
        while len(feed.frames) > 3 * FPS:
            feed.frames.popleft()

    def picture(self, at):
        """The newest frame made by server time at (the last one again if none is)."""
        for f in self.feeds:
            if f.size == self.size and f.frames:
                while len(f.frames) > 1 and f.frames[1][0] <= at:
                    f.frames.popleft()
                if f.frames[0][0] <= at:
                    self.last = f.frames.popleft()[1]
                break
        return self.last if self.last is not None and len(self.last) == len(self.black) else self.black

    def start_encoder(self):
        if self.video and self.size is None:
            sized = [f.size for f in self.feeds if f.size]
            self.size = sized[0] if sized else (720, 576)
            w, h = self.size
            self.black = bytes([16, 128]) * (w * h)
        try:
            self.encoder = Encoder(self.opts, self.size if self.video else None, self.server.log)
        except Exception as e:
            self.encoder = None
            self.message = "cannot run ffmpeg: %s" % e
            return
        # the two start together: the sound from the first picture's time
        self.frame = -(-self.pos * FPS // RATE)
        self.pos = self.frame * (RATE // FPS)
        self.server.log("broadcast", self.by, "ffmpeg:", self.encoder.shown)

    async def run(self):
        reported = 0.0
        started = None
        try:
            while not self.stopping:
                now = time.monotonic()
                if self.encoder is not None and not self.encoder.alive():
                    self.message = "ffmpeg stopped: %s - again in 3 s" % self.encoder.status.get("message", "")
                    self.server.log("broadcast", self.by, self.message)
                    self.encoder.stop()
                    self.encoder = None
                    self.next_start = now + 3.0
                if self.encoder is None and now >= self.next_start:
                    self.start_encoder()
                    started = started or now
                    if self.encoder is None:
                        self.next_start = now + 3.0
                # the sound and the pictures due by now less DELAY
                target = int((now - DELAY - self.epoch) * RATE)
                if target - self.pos > RATE:      # fell far behind: from now
                    self.pos = target - RATE // 10
                    self.frame = self.pos * FPS // RATE
                n = target - self.pos
                if n > 0:
                    pcm = mix([f.take(self.pos, n) for f in self.feeds]) if self.feeds else bytes(n * 4)
                    self.pos += n
                    if self.encoder:
                        self.encoder.put(self.encoder.audio_q, pcm)
                if self.video and self.black is not None:
                    while self.frame * RATE // FPS < self.pos:
                        frame = self.picture(self.epoch + self.frame / float(FPS))
                        if self.encoder:
                            self.encoder.put(self.encoder.video_q, frame)
                        self.frame += 1
                if now - reported >= 1.0:
                    reported = now
                    st = dict(self.encoder.status) if self.encoder else {}
                    self.notify({"live": True, "by": self.by, "feeds": len(self.feeds), "seconds": now - started if started else 0.0,
                                 "fps": st.get("fps", 0.0), "kbps": st.get("kbps", 0.0), "speed": st.get("speed", 0.0),
                                 "message": st.get("message", self.message) if self.encoder else self.message})
                await asyncio.sleep(TICK)
        finally:
            if self.encoder:
                enc, self.encoder = self.encoder, None
                await asyncio.get_running_loop().run_in_executor(None, enc.stop)

    def stop(self, why="stopped"):
        if not self.stopping:
            self.stopping = True
            self.message = why
            self.notify({"live": False, "by": self.by, "message": why, "feeds": 0})


class Client:
    def __init__(self, server, reader, writer):
        self.server, self.reader, self.writer = server, reader, writer
        self.user = None
        self.joined = 0.0
        self.uploads = {}   # id -> {"file", "path", "bytes", "got", "name", "meta"}
        self.token = secrets.token_hex(16)   # its session feed's
        self.feed_writer = None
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
        self.session = None  # the session broadcast, and who started it
        self.starter = None
        self.allow = [ipaddress.ip_network(n) for n in cfg.get("relay_allow", [])]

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
            if c is self.starter:
                self.stop_session("%s left" % c.user)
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
        if self.session:
            self.ask_feed(c)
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
            elif kind == "broadcast":
                self.start_session(c, msg)
            elif kind == "broadcast-stop":
                if self.session:
                    self.stop_session("stopped by %s" % c.user)
                else:
                    c.send({"type": "broadcast", "live": False, "message": "not live", "feeds": 0})
            await c.writer.drain()

    # --- the session broadcast -------------------------------------------------------------------

    def ask_feed(self, c):
        c.send({"type": "feed", "token": c.token, "port": int(self.cfg["relay_port"]), "video": c is self.starter and self.session.video})

    def start_session(self, c, msg):
        if self.session:
            c.send({"type": "broadcast", "live": True, "by": self.session.by, "message": "already live (%s)" % self.session.by})
            return
        url = str(msg.get("url", ""))
        if not url:
            return
        opts = {"url": url, "vkbps": int(msg.get("vkbps", 2500)), "akbps": int(msg.get("akbps", 160)), "encoder": str(msg.get("encoder", "gpu"))}

        def notify(status):
            for x in self.clients:
                x.send(dict(status, type="broadcast"))
        self.starter = c
        self.session = Broadcast(self, opts, c.user, bool(msg.get("video", True)), notify)
        self.log("session broadcast by", c.user)
        for x in self.clients:
            self.ask_feed(x)

    def stop_session(self, why):
        b, self.session, self.starter = self.session, None, None
        if not b:
            return
        b.stop(why)
        self.log("session broadcast:", why)
        for x in self.clients:
            x.send({"type": "feed-stop"})
            if x.feed_writer:
                try:
                    x.feed_writer.close()
                except Exception:
                    pass

    # --- the stream port: session feeds and streams of their own ---------------------------------

    async def handle_feed(self, reader, writer):
        peer = writer.get_extra_info("peername")
        b = feed = None
        solo = False

        def say(msg):
            try:
                writer.write((json.dumps(msg) + "\n").encode())
            except Exception:
                pass
        try:
            head = json.loads(await asyncio.wait_for(reader.readline(), timeout=10) or b"{}")
            if head.get("token"):
                owner = next((x for x in self.clients if x.token == head["token"]), None)
                if not owner or not self.session:
                    say({"type": "end", "message": "no session broadcast"})
                    return
                b = self.session
                owner.feed_writer = writer
                feed = Feed(owner.user)
                say({"type": "status", "message": "feeding the session broadcast"})
            else:
                host = ipaddress.ip_address(peer[0])
                if not any(host in n for n in self.allow) or not head.get("url"):
                    self.log("stream refused from", peer)
                    say({"type": "end", "message": "not from here (relay_allow)" if head.get("url") else "no url"})
                    return
                opts = {k: head[k] for k in ("url", "vkbps", "akbps", "encoder") if k in head}
                solo = True
                feed = Feed(str(peer[0]))
                b = Broadcast(self, opts, "stream from %s" % peer[0], bool(head.get("video")),
                              lambda st: say(dict(st, type="status" if st.get("live") else "end")))
                self.log("stream from", peer)
            v = head.get("video")
            if isinstance(v, dict) and v.get("format") in ("yuyv422", "h264"):
                feed.size = (int(v["width"]), int(v["height"]))
                if v["format"] == "h264":
                    feed.decoder = Decoder(feed, *feed.size)
                if b.video and b.size is None and b.encoder is None:
                    b.next_start = min(b.next_start, time.monotonic())   # the picture is here: start now
            b.feeds.append(feed)
            while not b.stopping:
                hdr = await reader.readexactly(5)
                n = struct.unpack("<I", hdr[1:])[0]
                if n < 8 or n > 16 << 20:
                    raise ValueError("bad packet")
                data = await reader.readexactly(n)
                stamp = struct.unpack("<d", data[:8])[0]
                if hdr[:1] == b"A":
                    b.put_audio(feed, stamp, data[8:])
                elif hdr[:1] == b"V":
                    b.put_video(feed, stamp, data[8:])
                await writer.drain()
        except (asyncio.IncompleteReadError, ConnectionError, asyncio.TimeoutError, ValueError, OSError) as e:
            if not isinstance(e, asyncio.IncompleteReadError):
                self.log("stream", peer, type(e).__name__, e)
        finally:
            if feed and feed.decoder:
                await asyncio.get_running_loop().run_in_executor(None, feed.decoder.stop)
            if b and feed in b.feeds:
                b.feeds.remove(feed)
            if solo and b:
                b.stop("the core stopped")
                self.log("stream from", peer, "ended")
            try:
                writer.close()
            except Exception:
                pass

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
    relay = await asyncio.start_server(server.handle_feed, cfg["listen"], int(cfg["relay_port"]), limit=1 << 20)
    server.log("listening on %s:%s, %d user(s), loops into %s; streams on %s" % (cfg["listen"], cfg["port"], len(cfg["users"]), cfg["storage"], cfg["relay_port"]))
    async with srv, relay:
        await asyncio.gather(srv.serve_forever(), relay.serve_forever())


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
