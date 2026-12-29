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

### When a login fails

The server says exactly why in its `error`: there is no such user (names are case-sensitive), the
password is wrong, the client speaks another protocol or version, or no name was given, with a
`reason` code beside the words (`unknown-user`, `wrong-password`, `protocol`, `version`, `no-user`).
`"explain": false` in the config folds the first two back into "wrong user name or password"
(`refused`) for a server that should not say who exists; the timing is the same either way.

Every client (the plugin, the standalone, the brain) turns a failed login into a report: the
reason, what it was doing (finding the host, connecting, waiting for the challenge, waiting to be
let in), the address it reached, the server's words and code, the PBKDF2 rounds, how long it took,
and what to try. It pops up as a LOGIN FAILED alert (the plugin's has COPY, the brain's RETRY),
once for each new way of failing, not on every retry. A refusal stops the retrying: the server
would only say the same again.

### The stats page

The server also answers plain HTTP on the next port up (`7701` by default; `"web"` in the config
sets it, `0` turns it off), on the same address the session listens on. `/` is a page that shows
who is in (from where, for how long, what they sent and received, how full their queue is, how far
an upload has got) and which users are not; CPU, memory, network and loop lag over the last five
minutes, sampled once a second; the store (loops, files, bytes taken, what is arriving) and the
disk it is on (free, free to the server's user, size); totals since the start; and the last log
lines. `/stats.json` is the same numbers for anything else that wants them. It changes nothing and
has no login, but it names users and their addresses: keep it on the LAN.

Loop lag is how late a one-second timer wakes on the server's one thread. Everything a peer sends
waits behind whatever else that thread is doing, so it is the number to watch when a session feels
slow.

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

## plugin/ — the session as a VST3

```sh
cmake -S telepathy -B telepathy/build -G Ninja -DTELEPATHY_PLUGIN=ON   # the first configure downloads JUCE
cmake --build telepathy/build --target telepathy-plugin_VST3
# -> telepathy/build/plugin/telepathy-plugin_artefacts/<config>/VST3/Telepathy.vst3
```

It builds as a **VST3 and a standalone**. The standalone is `telepathy-plugin_artefacts/<config>/
Standalone/Telepathy.exe`, and its Options button opens JUCE's own device selector: the device type
(WASAPI, DirectSound, ALSA, CoreAudio, and ASIO when it is built in), the input and output device,
the channels, the rate and the buffer size. Two things about it:

- **ASIO needs a licence.** Steinberg's SDK may not be redistributed, so it cannot be fetched the way
  JUCE is. Point `-DTELEPATHY_ASIO_SDK=<path>` at the SDK's `common/` folder, the one holding
  `iasiodrv.h`, and the standalone offers ASIO too. Without it Windows still has WASAPI, shared and
  exclusive, and DirectSound, which need nothing.
- **Its input starts muted.** JUCE mutes a standalone's input when the plugin has both input and
  output, because speakers feeding a microphone is a feedback loop. Press *Unmute Input* to send
  anything to the session.

**The standalone keeps a transport of its own**, and has to: a plugin host always has one, and the
standalone has none at all - JUCE only fits a playhead to an iOS Inter-App Audio device - while
everything here, playing and recording alike, is placed on a bar grid. So PLAY, STOP and a tempo
appear in the panel only when the host gives us none. Joined to a session with a leader, that
transport follows the leader instead: the leader's anchor says a tick at a moment on the server's
clock, and the clock sync makes that moment comparable with ours, so the grids line up rather than
merely running at the same speed. In a plugin host none of this applies and the host's own grid is
followed, untouched.

JUCE 8.0.9, fetched by CMake; x86-64, Windows and Linux. `-DTELEPATHY_PLUGIN=ON` is needed because
the server has no use for JUCE and should not wait for it. `TELEPATHY_INSTALL_PLUGIN` is on, so each
build also drops the bundle into the system's VST3 folder and no host can load a stale copy:
`C:\Program Files\Common Files\VST3` on Windows, `~/.vst3` on Linux. The Windows folder belongs to
the system, so an ordinary account cannot write to it until someone grants it — once, elevated:

```powershell
New-Item -ItemType Directory -Force "$env:CommonProgramFiles\VST3"
icacls "$env:CommonProgramFiles\VST3" /grant "$($env:USERNAME):(OI)(CI)M"
```

Turn `-DTELEPATHY_INSTALL_PLUGIN=OFF` if you would rather leave that folder alone and point the host
at the build output instead.

A host that still does not list the plugin is usually not looking in a VST3 folder at all. FL Studio
builds its search paths when it installs, and it adds no VST3 entry if the folder did not exist
then: Options → Manage plugins → add the folder, then find plugins. The plugin is an effect
(`IS_SYNTH FALSE`), so it appears in a mixer insert slot, never among the generators.

The plugin speaks the protocol through `telepathy-client`, the same library the tests use, so there
is one implementation of it and not two.

- **Two panels, never both.** Before joining there is the login: server, port, user, password, and
  what went wrong if it did. Once in, that panel is gone — fields and all — and the session's panel
  takes its place. Mixing them leaves a panel that is mostly disabled controls, and a password field
  for a session already joined. The view follows the session's state, not a button.
- **Slots.** A session is `telepathy::maxSlots` — eight — places, and all eight are on the panel from
  the moment you are in, free ones included, so the room left in the session is as plain as the room
  taken. A peer holds their slot while they are in the session and for as long after as their last
  loop is still playing, so the panel does not reshuffle under the mouse when somebody comes or goes.
  Each slot draws its loop as a waveform, with the part already played brighter, and carries **M**
  and **S** — solo wins over mute, as in every mixer — and a gain bar that is dragged. Your own slot
  shows the take you are sending and has no M, S or gain: what goes out is set by `INPUT`.
  Mute, solo and gain belong to the slot, not to the loop in it, because a peer sends a fresh loop
  every few bars and anything keyed by loop id would be forgotten at once.
- **Sending and fetching are always on.** Neither is a setting. Recording arms itself the moment you
  are in the session and disarms when you leave; every take goes out as it is finished, and every
  loop the session has is fetched as the session hears of it. A peer that takes without giving, or
  sits there deaf, is a bug rather than a thing to configure.
- **Playing in time.** A loop is placed on the host's own bar grid: its position is worked out from
  `ppqPosition` every block rather than counted on from where it started, so it cannot drift, and a
  host that loops its timeline or is dragged about still lands in the right place. A loop recorded
  at another tempo is played to fit the host's, which keeps it locked to the bar at the cost of its
  pitch - better than letting it slide. When the tempos agree, which is the normal case, nothing is
  resampled at all. The panel says so when they do not agree.
- **Recording.** A take starts on a bar line and ends on the one `bars` later. A take that was not
  heard whole - the transport stopped, the timeline jumped, the tempo moved far enough that it would
  not fit - is thrown away rather than sent as something it is not, and counted as dropped.
- **Threads.** The audio thread allocates nothing, frees nothing and takes no lock. Loops are
  decoded and resampled on the message thread and handed over through a queue; whatever they displace
  goes back the same way to be deleted. The session's own thread is inside `telepathy::Client` and
  never touches the audio thread.
- **The look** is the GLITCH cell's, ported from `brain/src/MIXER/GLITCH/panel.lua`: the same palette,
  the same five-by-five pixel letters, the night sky and its horizon, glass boxes with neon edges.
  No system font is used for anything but the four text fields.
- **The password is saved, sealed to this machine.** It goes in the host's project file (and the
  standalone's settings) BlowFish-encrypted under a key made from the computer's name and the
  account's login name, as `v1:` and base64. That keeps it out of plain sight in a project that is
  copied and shared, and on another machine it simply does not open, so the field comes up empty.
  It is not protection against someone who has this account: they can open it the same way.
- **Small letters do not glow.** The glow is only drawn from four-pixel dots up, and never wider
  than 0.4 of one, so the smallest text stays sharp; labels wrap rather than run under buttons.

## android/ — the session on a phone

A JUCE app for Android, built for the realme phone on the bench (Android 16, arm64). It logs in
with SERVER, PORT, USER and PASSWORD, and once in, the session screen takes over:

- **The eight slots**, as in the plugin: who holds each, their loop's waveform with the part already
  played brighter, bars, tempo and length, mute (M), solo (S), and how loud (drag the bar). Your own
  slot shows what you last sent. One column when there is room for eight readable rows, two otherwise.
- **The transport.** PLAY/STOP, the tempo (- and +), TEMPO: LEADING or FOLLOWING, and BARS (1 to 16) a
  take is. While another peer leads, their start and stop are followed, so the button only says
  STOPPED or PLAYING; TEMPO: LEADING takes it over.
- **The input.** INPUT opens the list of what Android can record from: the system default, the
  built-in microphone, a USB interface or headset when one is plugged in (LOOK AGAIN after plugging
  one in, since Android's list is read once). The call line, the system mix and the FM tuner are left
  out. SEND says whether the input is recorded and sent (on by default; a take in progress is thrown
  away when it goes off), MONITOR plays it back on the phone (off by default: a phone's speaker next to
  its microphone howls), and the meter shows how loud it is, red when it clips.
- **LOG** shows the log over the slots; **LEAVE** goes back to the login.

The sound is the plugin's own processor (`plugin/Source/Plugin.cpp` with `LoopPlayer`, `LoopCapture`
and `Neon`), compiled into the app as it is: Oboe drives it (`android/Source/Audio.cpp`) the way a
host would, so fetching, playing on the bar grid, recording whole bars, FLAC and uploading behave
exactly as in the VST and the standalone. Its transport is its own, as in the standalone, and follows
the session's leader. The only thing added to the plugin for the phone is `setSending`, which the VST
and the standalone never turn off. The microphone is asked for when the app starts; without it the app
only listens.

The log goes to three places at once: the screen, logcat under the tag `Telepathy`, and a file,
`telepathy.log` in the app's data folder (started again past 512 KB):

```
adb logcat -s Telepathy
adb shell run-as org.twonk.telepathy cat Telepathy/telepathy.log
```

It draws through OpenGL, and both builds are optimised (`-O3`, the debug one too). Without the GPU,
JUCE draws in software and Android has it redraw the whole screen for every change, a key pressed
or the caret blinking: on the phone that was 50 to 60 ms a frame in an unoptimised build and 25
optimised, enough to make typing and deleting lag. Through OpenGL only what changed is drawn, in
0.5 to 3 ms.

The server, port and user are kept between runs. The password is not kept at all yet; it will go
into the Android keystore, and never into a file as it is.

```
powershell -ExecutionPolicy Bypass -File telepathy\android\build.ps1 -Run -Log
```

The script writes a Projucer project (`Telepathy.jucer`) into
`%USERPROFILE%\Twonk-build\telepathy-android`, with every source referred to where it is in the
repository. Projucer makes the Gradle project from that, and Gradle builds the APK there and not on
the share. `adb install -r` puts it on the phone, `-Run` starts it, and `-Log` follows the log. Use
`-NoInstall` to build only. JUCE's CMake has no Android support, which is why Projucer is used.

What it needs on Windows, and where it is here:

| | |
|---|---|
| JDK 17 (Gradle's) | `C:\Android\jdk-17` (the script sets `JAVA_HOME`; the Java on the PATH is a 25 JRE) |
| Android SDK | `C:\Android`: `platform-tools` (adb), `platforms/android-36`, `build-tools/36.0.0`, `cmake/3.22.1` |
| NDK | `C:\Android\ndk\28.1.13356709`, the one JUCE 8.0.9's Projucer asks for |
| SDK manager | `C:\Android\cmdline-tools\latest\bin\android.exe --sdk=C:\Android sdk install <package>` |
| Projucer | built from the plugin build's JUCE, `%USERPROFILE%\Twonk-build\projucer\...\Release\Projucer.exe` |
| JUCE and asio | the plugin build's copies, under `%USERPROFILE%\Twonk-build\telepathy\_deps` |

Gradle itself and the Android Gradle plugin are downloaded on the first build (a few hundred MB);
the network here drops now and then, so run it again if that times out.

On the phone, developer options and USB debugging have to be on, and this computer allowed.

## It has taken over from the Python server

The Python server is stopped and gone, and this one is the live one, on `192.168.41.1:7700`. It is
bound to that address alone and not to every interface: the host is a gateway with tunnels and a
second LAN on it, and a session has no business being reachable from any of them.

Nothing was carried over, and nothing could be: the Python server's folder was already gone from
disk when it was stopped, so the config with every user's key went with it, and the salt changed with
the name anyway. Every password is set again with `adduser`, which is the only way it could have
gone.

It does not survive a reboot — there is no systemd unit yet, only `start.sh`, which refuses to run a
second copy.

## What is not here yet

- **The live mix.** `A` frames are read and dropped. The Python server mixed every peer's sound at
  its timestamps, 0.6 s behind the server clock, and fed ffmpeg. That comes back when loop
  playing works.
- **Video.** The Python server also decoded the Pi's H.264 and composed a picture. Audio is what
  matters for now, so while this server is the live one the brain's `THE SESSION` broadcast works
  for sound and has no taker for its picture. The brain needs no change for that.
- **ffmpeg** belongs here and only here. No client runs it: the VST plugin uses JUCE's FLAC and
  raw PCM, and nothing else.
