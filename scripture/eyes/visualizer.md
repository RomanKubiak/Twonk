# twonk visualizer — shaders on the Pi Zero → analog TV

A second, tiny display board for the project: a **Raspberry Pi Zero** (the original
Zero 1 — the Zero 2W that used to do this job died) runs **GLSL fragment shaders**
full-screen out of its **composite video** output to an analog TV/CRT, reacting to
the audio the **RPi 3B** (the main twonk brain) is making.

The Zero has exactly the two things this needs: composite out on the unpopulated
**"TV"** pads, and a **VideoCore IV** GPU that runs **OpenGL ES 2.0**. Keep shaders
simple and the internal resolution low — composite's softness flatters it, and the
single-core 1 GHz board holds ~25–30 fps on light shaders but chokes on heavy ones.

We render with **[glslViewer](https://github.com/patriciogonzalezvivo/glslviewer)**
rather than hand-rolling EGL, because it already gives us full-screen GLES on the Pi,
an **`--audio`** capture-as-`sampler2D` texture (same FFT+waveform idea as Shadertoy's
`iChannel0`), and live uniforms over **OSC** for later MIDI-driven params.

## Files

| file | what |
|------|------|
| `../../eyes/visualizer/shaders/rgbaxes.frag` | **default** — Shadertoy `M3BXzm` ported: 3 rotating RGB axes, audio-tinted |
| `shaders/groove.frag`  | alt — pointy-top **hex** field (matches the core UI) as a radial spectrum |
| `run.sh`               | launches glslViewer with the right flags for the Zero |
| `../../eyes/visualizer/setup/config.txt.append`        | composite + GLES + low-res framebuffer boot config |
| `../../eyes/visualizer/setup/twonk-visualizer.service` | systemd unit to boot straight into the visual |
| `../../eyes/visualizer/setup/usb-audio-gadget.sh`      | optional cable-only UAC2 audio feed from the 3B |
| `../../eyes/visualizer/osc/osc_recv.c` / `osc_send.c`  | zero-dep debug tools to test the OSC link (`make` in `osc/`) |

## The signal chain

```
RPi 3B (twonk core: SfzEngine mix + sequencer)
        │  audio mix
        ▼
  ── audio to the Zero ──  (pick ONE, see "Feeding audio")
        ▼
RPi Zero: glslViewer  --audio <id>  shader.frag   →  u_tex0 (FFT+waveform)
        │  composite video (TV pads)
        ▼
   analog TV / CRT
```

No changes to the 3B's C++ are needed: the visual is driven purely by the audio
signal. (OSC/MIDI params are an optional extra — see the end.)

## Feeding audio to the Zero — pick one

**A. USB audio dongle on the Zero (recommended, most reliable).**
Plug a cheap USB sound card into the Zero and run a line from the mixer's / 3B's
analog **line-out** into its input. The Zero is just a normal USB host; power it
from the PWR port. `glslViewer --audio` lists it; set `AUDIO_ID` to it. Fully
decouples the two Pis — only an audio cable connects them. No `dwc2`, no gadget.

**B. USB-audio gadget (cable-only, finicky).**
One USB cable: the Zero becomes a UAC2 **gadget**, the 3B is the host and plays its
mix over USB, and on the Zero that arrives as a capture device. Needs
`dtoverlay=dwc2` (in `config.txt.append`) and `../../eyes/visualizer/setup/usb-audio-gadget.sh`. Elegant
but the loopback is the touchy part; fall back to **A** if it misbehaves.

Either way: find the capture id with `glslViewer --audio` (lists devices), then set
`AUDIO_ID` in `run.sh`/the service.

## One-time setup on the Pi Zero

1. **Solder the TV header** (the unpopulated pads labelled `TV`) and wire it to an
   RCA jack: centre pad → tip, adjacent pad → ground.
2. **Boot config:** append `../../eyes/visualizer/setup/config.txt.append` to `/boot/firmware/config.txt`.
   Set `sdtv_mode` (2 = PAL, 0 = NTSC) for your TV. HDMI must be unplugged/disabled
   so composite is active.
3. **Build glslViewer** for the Zero's GLES path:
   ```bash
   sudo apt install git build-essential cmake libdrm-dev libgbm-dev \
                    libegl1-mesa-dev libgles2-mesa-dev librtaudio-dev libasound2-dev
   git clone https://github.com/patriciogonzalezvivo/glslViewer
   cd glslViewer && git submodule update --init
   make DRIVERS=gbm         # gbm/DRM build = no X needed; matches vc4-fkms-v3d
   sudo make install
   ```
   Smoke-test early: `glslViewer shaders/groove.frag -E screenshot,/tmp/t.png` — if
   you get `FBO: not complete` or `Unable to get DRM resources`, recheck that the
   overlay is `vc4-fkms-v3d` (not full KMS) and that libgbm/libdrm were present.
4. **Copy this folder** to the Zero (e.g. `/home/pi/twonk/visualizer`) and test:
   ```bash
   AUDIO_ID=0 ./run.sh                 # default rgbaxes.frag
   AUDIO_ID=0 ./run.sh shaders/groove.frag
   ```
5. **Autostart:** edit paths/`User=`/`AUDIO_ID` in
   `../../eyes/visualizer/setup/twonk-visualizer.service`, then
   `sudo cp` it to `/etc/systemd/system/` and `sudo systemctl enable --now
   twonk-visualizer`.

## Writing / porting shaders

glslViewer uses its **own** uniforms and a plain `main()` + `gl_FragColor` (not
Shadertoy's `mainImage`). The uniforms the shaders here use:

| glslViewer | meaning | Shadertoy equivalent |
|-----------|---------|----------------------|
| `uniform vec2 u_resolution`  | viewport px | `iResolution.xy` |
| `uniform float u_time`       | seconds     | `iTime` |
| `uniform sampler2D u_tex0`   | `--audio` device (FFT+waveform) | `iChannel0` (sound) |

To port a Shadertoy shader: rename those uniforms, turn `mainImage(out c, in fc)`
into `void main()` with `gl_FragCoord.xy` for `fc` and `gl_FragColor` for `c`, use
`texture2D()` not `texture()`, and keep it **GLES 2.0-safe** (no non-constant loop
bounds, `precision mediump float;`). `rgbaxes.frag` is exactly that port of
Shadertoy `M3BXzm` and is a good template. The audio texture's FFT/waveform row
order is version-dependent, so sampling both heights (as `groove.frag` does) is the
robust pattern.

For the C2's zeroapp, a Shadertoy file saved as is in `eyes/shaders/` converts in place with
`python3 -I eyes/shaders/tools/shadertoy2zero.py file.frag` (it adds the header, the
`p_speed`/`p_bright`/`p_beat` parameters and `main()`, then checks it with
`glslangValidator`). The Mali-450 takes GLSL ES 1.00 only: arrays of vectors built with
`vec2[N](...)` do not compile, so `SDF_arbitary_2D_polygon.frag` passes its corners as
separate arguments instead. `eyes/c2/armbian/install.sh` then compiles zeroapp on the C2 and
installs the shaders. How fast each one draws there is in c2.md, under "Frame rate per shader".

## Beat/trigger reactivity over OSC (sender + receiver)

The audio texture handles *spectral* reactivity; OSC adds *event* reactivity straight
from the sequencer — tight, sample-choice-aware beat pulses that an FFT can't give you.

**Receiver:** glslViewer itself, via `-p <port>` (run.sh listens on `8000` by
default; set `OSC_PORT=` empty to disable). It maps an OSC address onto a uniform:
`/u_hit 1.0` → `uniform float u_hit;`.

**Sender:** built into the 3B core (`core/OscSender.*`, hooked into `App::triggerSteps`).
It's off until you point it somewhere:

```bash
# on the 3B, launch the core with the Zero's address + glslViewer's port
TWONK_OSC_TARGET=visualizer.local:8000 ./twonk
```

It then streams these every UI frame (so a stateless shader gets smooth envelopes
without feedback buffers):

| uniform | type | meaning |
|---------|------|---------|
| `u_hit`        | float | any track firing → kicks to velocity, decays ~0.3 s |
| `u_trk0`..`u_trk7` | float | per-track trigger envelopes (route colour/section per track) |
| `u_bpm`        | float | current tempo |
| `u_play`       | float | 1.0 while the transport runs, else 0.0 |

Both bundled shaders already react to `u_hit` (and ignore it gracefully — it defaults
to 0 — when no sender is connected, so they still run on audio alone).

**Testing the link** without the full app, from the `osc/` folder:

```bash
make
./osc_recv 8000                       # watch what arrives on this machine
./osc_send 127.0.0.1 8000 /u_hit 1.0  # or poke glslViewer directly
```

Adding more reactivity is now a one-liner on each side: send a new `/u_xxx` from
`App::sendOsc` and declare `uniform float u_xxx;` in the shader. CC/mod data (e.g.
filter cutoff) would plug in the same way.
