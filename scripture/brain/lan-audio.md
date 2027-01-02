# LAN audio

The stereo master to a computer on the local network. [LanAudio.hpp](../../brain/src/NETWORK/LanAudio.hpp),
[LanAudio.cpp](../../brain/src/NETWORK/LanAudio.cpp), set on CONFIG > NETWORK ([manual](../manual/config.md#lan-audio)), and the other end,
[listen.sh](../../brain/tools/lan-audio/listen.sh), for a computer with PipeWire.

## What it sends

RTP over UDP (RFC 3550), one way.

| | |
|---|---|
| Payload | L24 (RFC 3190): 24 bits, high byte first, left then right; payload type 96 |
| Rate | the engine's, 48 kHz as a rule |
| A packet | one block of the engine, 64 frames on the Pi 4 now, 192 at most: 750 packets a second, 2.5 Mbit/s with the headers |
| Timestamp | the engine's frame, from a random start. A block that is lost is a gap in it |
| Port | 5004, or what is written after the address |
| TTL | 1: it does not pass a router. Addresses that are not private (or multicast, 239.x) are refused |
| DSCP | EF, for networks that look |

It is neither encrypted nor asked for: who can read the network can hear it.

The audio thread puts its blocks into a [MasterTap](../../brain/src/AUDIO/MasterTap.hpp), as for the loops, the live stream and the Bluetooth
headphones; a thread of its own sends them. When the computer answers that nothing listens on the port, the page says so, and it goes
on sending. The settings are `lan.on` and `lan.to`.

## The other end

`listen.sh` runs a PipeWire client of its own with `module-rtp-source`, so nothing of the computer's own PipeWire is changed or
restarted. That module follows the brain's clock: with a sender 200 parts in a million too fast, 9 seconds came through without a
click. From the Pi 4 over a 1 Gbit/s
switch, 5626 packets in 15 seconds came without a loss, none more than 5.4 ms later than the first to come.

For GStreamer:

```sh
gst-launch-1.0 udpsrc port=5004 caps="application/x-rtp,media=audio,clock-rate=48000,encoding-name=L24,channels=2,payload=96" \
  ! rtpjitterbuffer latency=20 ! rtpL24depay ! audioconvert ! autoaudiosink
```

FFmpeg and VLC want a file `twonk.sdp`, opened with `ffplay -protocol_whitelist file,udp,rtp twonk.sdp`:

```
v=0
o=- 0 0 IN IP4 0.0.0.0
s=Twonk
c=IN IP4 0.0.0.0
t=0 0
m=audio 5004 RTP/AVP 96
a=rtpmap:96 L24/48000/2
```

## Tests

`make test_lanaudio` in `brain/test`: a packet's bytes, the addresses it takes, a stream to a socket of its own with a block missing, and
what it says when nobody listens.
