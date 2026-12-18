# telepathy/ — the session server and the protocol the peers speak

Network jam sessions: a server that keeps a session's peers, their shared tempo and the loops they
pass round, and the protocol a core or a plugin speaks to it. C++20 with standalone
[Asio](https://think-async.com/Asio/), builds on Windows and Linux from one CMake file.

It replaces `server/groovecan_server.py`, which was dropped from the tree in commit `209a98cc`
(recover it with `git show 209a98cc^:server/groovecan_server.py`). That server still runs on the
build host; see **Taking over from the Python server** below before stopping it.

```sh
cmake -S telepathy -B telepathy/build -G Ninja      # the first configure downloads Asio
cmake --build telepathy/build
telepathy/build/telepathy-test                      # the framing, the login, the store
telepathy/build/telepathy adduser NAME --config telepathy.json
telepathy/build/telepathy serve --config telepathy.json
python telepathy/test/smoke.py NAME PASSWORD --port 7700 --upload some.flac
```

On Windows the build needs a `vcvars64.bat` shell (MSVC and the Windows SDK); on Linux, g++ 14 or
newer. `--config` defaults to `telepathy.json` in the working directory, and the loops go in
`loops/` beside it. Only each password's derived key is stored, never the password.

## The protocol

One TCP connection on one port (7700) carries everything. Every frame is

    [kind : 1 byte]  [length : uint32 little-endian]  [payload]

`J` is a control message as JSON, `B` is a piece of a loop (a `uint32` request id, then bytes), `A`
is live sound (a `float64` server time, then 48 kHz interleaved stereo `int16`). Control stays JSON
so a capture is readable and nothing has to be invented twice; bulk goes binary beside it rather
than inside it. The full design, message by message, is the file comment of
[telepathy/include/telepathy/Protocol.hpp](../telepathy/include/telepathy/Protocol.hpp).

What changed from the Python server, and why:

| Then | Now | Why |
|---|---|---|
| JSON lines on 7700, binary feeds on 7710, and an upload's raw bytes following a JSON line on the same stream | one port, one framing, three kinds of frame | a reader had to switch framings mid-connection; now there is one loop over one socket |
| a loop is named by the file the server chose for it | a loop's id is the SHA-256 of its bytes | the same bars sent twice are stored once, a half-sent loop resumes at an offset, and a client's cache never goes stale |
| no way to get a loop back | `loops`, `fetch` → `blob` → `end` | a plugin can play what the other peers recorded, which is the point |
| `{"type": ...}` | `{"t": ...}` | shorter, and every message name is checked against one table |
| `pong` carries one server time | it carries when the server received and when it sent | the client takes the server's own delay out instead of assuming the trip is even both ways |
| the salt is `groovecan:<user>` | `telepathy:<user>` | the old name is gone; see the warning below |
| 20 000 PBKDF2 rounds, and an unknown user costs a PBKDF2 that a known one does not | 200 000 rounds at `adduser`, and a login is one HMAC either way | the rounds protect the stored key, not the handshake; a login's timing no longer says who exists |
| `line` | `tempo`, carrying `ppqn` and `beatsPerBar` too | a peer can work out where a bar starts, not only where a beat does |

**The login.** The server opens with `challenge` (a nonce and the iteration count). The peer answers
`hello` with `proof`, the HMAC-SHA256 of the nonce under PBKDF2-HMAC-SHA256(password,
`"telepathy:" + user`, iterations). Right or wrong it takes the same work and gets the same words,
and the refused peer is told why before the socket closes.

**The tempo.** The longest-joined peer leads. It sends `tempo` on every change and once a second:
the tick, the server time that tick is heard at, the tempo, and how ticks make bars. Everyone else
is sent it and lines up. A follower's `tempo` is ignored, which is how a plugin can follow a DAW
that will not be told anything.

**A loop, there and back.** `offer` (id, size, what it is) → `want` (send it, from this offset) or
`have` (those bytes are already here) → `B` frames → `done` → everyone gets `loop`. The server
checks the bytes hash to the id before it stores them, so a loop is never what it is not. Coming
back: `fetch` (id, offset) → `blob` → `B` frames → `end`.

## Taking over from the Python server

The Python server is running as pid 4121979 on `atom@192.168.41.1`, and **its folder no longer
exists on disk** — the config with every user's key, and the uploads, went with it. The users exist
only in that process's memory. If it is restarted before the users are added again, every login
fails. So: add the users to a `telepathy.json`, start this server on another port, move the cores
over, and only then stop the old one.

The salt changed with the name, so a user's stored key is not the one it was: every password has to
be set again with `adduser` whatever happens.

## What is not here yet

- **The live mix.** `A` frames are read and dropped. The Python server mixed every peer's sound at
  its timestamps, 0.6 s behind the server clock, and fed ffmpeg. That comes back when loop
  playing works.
- **Video.** The Python server also decoded the Pi's H.264 and composed a picture. Audio is what
  matters for now, so while this server is the live one the brain's `THE SESSION` broadcast works
  for sound and has no taker for its picture. The brain needs no change for that.
- **ffmpeg** belongs here and only here. No client runs it: the VST plugin uses JUCE's FLAC and
  raw PCM, and nothing else.
