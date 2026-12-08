# groovecan zero — visualizer (Buildroot appliance)

A Raspberry Pi **Zero 1** (BCM2835, ARMv6) that renders a fullscreen **GLSL fragment
shader to composite video** (PAL 720×576), reacting to the music the **RPi3B** plays.
It boots over USB from the 3B (rpiboot) into a RAM-only Buildroot image; there is no
local storage.

## How it fits together

```
RPi3B (core)  ──OSC/UDP over usb0 (10.55.0.1 → 10.55.0.2:8000)──▶  Zero: zeroapp
                                                                   │ KMS/DRM+GBM+EGL+GLES2
                                                                   ▼
                                                             composite TV
```

- The 3B's core streams **OSC** every frame (see `core/OscSender`, `core/VideoControl`):
  `/u_hit`, `/u_trk0..7`, `/u_bpm`, `/u_play`, plus the current shader's parameters
  (floats). `GROOVECAN_OSC_TARGET=10.55.0.2:8000` in `groovecan.service` points it at the
  Zero over the USB link.
- `zeroapp` (built from `zero2w/src/main.c`) opens the DRM device, makes a fullscreen
  GLES2 surface via GBM/EGL, and renders a fragment shader, feeding the OSC values in
  as uniforms. No audio is captured on the Zero — reactivity is entirely OSC-driven
  (the 3B analyses its own output mix and sends the result as parameters).
- The shader is chosen on the 3B (**VIDEO** tab, or the `video.shader` parameter from
  MIDI/HUI); `zeroapp` switches at runtime without restarting.
- Display, GL stack: `vc4-kms-v3d` kernel driver + **Mesa (vc4 gallium)** for
  EGL/GLES2/GBM, both enabled in `os/configs/groovecan_zero2w_defconfig`.

## Shader uniforms

A shader (`shaders/*.frag` at the top of the repo, GLSL ES 1.00) may use any of:

| uniform | set by | meaning |
|---------|--------|---------|
| `u_resolution` (vec2) | app | framebuffer size |
| `u_time` (float)      | app | seconds since start |
| `u_hit` (float)       | OSC | global trigger envelope (any track) |
| `u_trk0..u_trk7` (float) | OSC | per-track trigger envelopes |
| `u_bpm`, `u_play` (float) | OSC | tempo, transport state |
| `u_part[0..31]` (float) | OSC | PARTIALS' first 32 partial levels, -60..0 dB as 0..1 |
| `u_f0` (float) | OSC | PARTIALS' fundamental, Hz |
| any `@param` float    | OSC | the shader's own knobs (below) |

Unset uniforms default to 0, so shaders run standalone (with an idle animation).
Shipped: **`hex.frag`** (default — 8 track hexagons, the core's design language) and
**`rgbaxes.frag`** (the Shadertoy M3BXzm axes, beat-driven).

**`partials.frag`** is the PARTIALS synth's video loop: partial n is a dot on a log
spiral (one turn an octave), as bright as the partial is loud. The core's grabber reads
the same 32 spots off the picture and, with PARTIALS' FEEDBACK up, uses them as the
partials' gains, so whatever happens to the picture on the way (Spin, a video mixer, a
camera at the screen) reshapes the sound. The spot geometry is `Additive::videoSpot` on
the core; zeroapp reports its picture size (`/zero/size`) so the core can place them.

### Post effects

Over whichever shader runs, the VJ page's **EFFECTS** view layers any of PIXELATE, KALEIDO,
MIRROR, ZOOM, WAVE, VHS, NOISE, SOLARIZE, NEGATIVE, POSTERIZE, HUE and LEVELS, in an order you
set (top first). Each parameter is a slot with a base and modulation routes, like a shader's.
The 3B sends the chain as `/zero/fx ,s "pixelate vhs"` and the values as `/fx_<id>_<key> ,f`;
zeroapp generates one post shader from the chain (an effect samples the one before it), renders
the shader into a texture and runs the post shader over it. With no effect on there is no post
pass: the shader draws straight to the screen as before. VHS samples the picture before it three
times, so effects placed before VHS cost three times as much.

### Shader parameters (`@param`)

Declare a float uniform with an `@param` comment — `min max default label` — and it
becomes a knob and a modulation target on the 3B's VIDEO tab:

```glsl
uniform float p_speed;   // @param 0.0 8.0 1.0 Speed
```

Up to 8 per shader (the rest are ignored); one declaration per line; use a `p_` prefix
so they never collide with the built-in `u_*` feeds. `zeroapp` applies the defaults when
it loads the shader. On the 3B each parameter is

    value = clamp(base + Σ amount_i · source_i, 0, 1)  → mapped to [min, max]

with up to 8 routes. A source is any clock phase/pulse, sequencer trigger/position, audio
level/band of the output mix, or **any core parameter** (so MIDI and the HUI reach the
visuals through whatever they already control). The shader choice, the bases and the
route amounts are core parameters too (`video.shader`, `video.param.N`,
`video.param.N.mod.R`), so a HUI can drive them directly. Routings are saved per shader
in `~/.local/share/groovecan/groovecan/video.conf` on the 3B.

### OSC protocol

| direction | message | meaning |
|-----------|---------|---------|
| 3B → Zero | `/<uniform> ,f v` | set a float uniform by name |
| 3B → Zero | `/zero/list` | request the catalog (also the 3B's 3 s keep-alive) |
| 3B → Zero | `/zero/shader ,s file` | switch shader (a file name from the shader dir) |
| Zero → 3B | `/zero/begin ,ii n cur` | catalog start: shader count, index of the running one |
| Zero → 3B | `/zero/item ,isi i file nparams` | one shader |
| Zero → 3B | `/zero/param ,iisfffs i p uniform min max def label` | one of its parameters |
| Zero → 3B | `/zero/end ,i n` | catalog complete (the 3B drops incomplete ones) |
| Zero → 3B | `/zero/current ,s file` / `/zero/error ,s text` | reply to `/zero/shader` |

The shader dir is rescanned on every `/zero/list`, so a shader pushed with `os.sh app`
appears on the 3B within seconds. A shader that fails to compile is reported (the
error shows on the VIDEO tab) and the previous one keeps running.

## Build, flash, and update

Full image (run on the dev machine; uses podman):

```bash
cd zero2w/os
./os.sh build                 # -> ../build/os/images/rpiboot/
./os.sh deploy groovecan      # copy to the 3B and reset the Zero (boots the new image)
```

**Update just the app — no image rebuild** (the whole point of the split):

```bash
./os.sh app groovecan         # cross-compile src/main.c, push to the running Zero, restart
```

`os.sh app` compiles against the staging sysroot, rsyncs `zeroapp` + the shaders to the
running Zero (reached through the 3B at `10.55.0.2`), and restarts the supervisor
(`/etc/init.d/S90zeroapp`). The app runs under `zeroapp-run`, which respawns it, so a
`killall zeroapp` also hot-swaps a freshly pushed binary. Because the rootfs is in RAM,
a reboot reverts to the baked-in app — reflash (`deploy`) to make an app change permanent.

```bash
./os.sh shaders groovecan     # make the Zero's shaders match shaders/, restart the app
```

The same goes for shaders: `os.sh shaders` lasts until the Zero reboots; `./os.sh && ./os.sh deploy
groovecan` bakes the contents of `shaders/` into the image.

The 3B picks the running shader over OSC; `ZEROAPP_SHADER` (e.g. `rgbaxes.frag`) for
`zeroapp-run` only sets the one shown until the 3B connects.

## SSH / access

Login is `root` by key (Dropbear). Authorized keys are baked from
`os/local/authorized_keys` (gitignored): the dev machine (`atom@scrotum`) and the 3B
(`groovecan-3b->zero`, `~/.ssh/zero_deploy`). Reach the Zero from the dev machine with
`ssh -J groovecan root@10.55.0.2`, or from the 3B with
`ssh -i ~/.ssh/zero_deploy root@10.55.0.2`.
