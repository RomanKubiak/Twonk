# Codebases and builds

Separate codebases, each with its own pinned build environment:

| Dir | Target | Toolchain | Output |
|-----|--------|-----------|--------|
| [brain/](../brain/) | Raspberry Pi 4, the core (Raspberry Pi OS trixie, or its own Buildroot image) | aarch64-linux-gnu-g++ 14, SDL 2.32, Dear ImGui 1.92.9 | `brain/build/aarch64/twonk` |
| [eyes/c2/](../eyes/c2/) | zeroapp, the shader visualizer: the ODROID-C2 (Armbian, built on the C2) and the Pi Zero (Buildroot) | gcc, EGL/GLES2 | `/usr/local/bin/zeroapp` on the C2 |
| [limbs/teensy/](../limbs/teensy/) | Teensy 4.0 + Audio Shield (SGTL5000), the sound engine | PlatformIO, Arduino framework (`board = teensy40`) | `limbs/teensy/.pio/build/teensy40/firmware.hex` |
| [limbs/odyssey/](../limbs/odyssey/) | Waveshare Core2350B (RP2350B + 8 MB PSRAM) + PCM5102 I2S DAC, a multitimbral ARP-Odyssey-style synth | C++17, Pico C SDK 2.1.1 + TinyUSB, arm-none-eabi-gcc 12 | `limbs/odyssey/build/odyssey.uf2` |
| [limbs/evolver/](../limbs/evolver/) | Teensy 4.1 + audio shield Rev D, a DSI Evolver simulation that poly-chains with the hardware | C++17, PlatformIO + Teensy audio library | `limbs/evolver/.pio/build/teensy41/firmware.hex` |
| [telepathy/](../telepathy/) | the network session server and its protocol: x86-64 Windows and Linux | C++20, standalone Asio 1.30, CMake + Ninja (MSVC or g++ 14) | `telepathy/build/telepathy` |

The `podman`-based codebases (`brain/`, `eyes/c2/` for the Pi Zero, `limbs/odyssey/`, `limbs/prophet/`) need only `podman` on the host; the first build of each image downloads its toolchain and takes a few minutes. The Teensy firmware (`brain/mixer/`, `limbs/evolver/`, `limbs/teensy/`) build with [PlatformIO](https://platformio.org/) instead.

[limbs/mangler/](../limbs/mangler/) is a git submodule (its own repo); run `git submodule update --init --recursive` after cloning.

## brain/ — the core: touch UI, sequencer and audio/MIDI engine (C++17, SDL2 + Dear ImGui)

```sh
brain/build.sh                          # cross build -> build/aarch64/twonk (+ fonts/, cells/)
brain/build.sh host                     # native build to run on the desktop
brain/build.sh screenshot --play        # headless render -> brain/build/screenshot.png
brain/build.sh deploy atom@twonk run   # copy to ~/twonk on the core, run fullscreen on KMS/DRM
brain/build.sh install-service atom@twonk   # start the app at boot (twonk.service)
```

- Cells, plugins that run as processes of their own: [brain/cells.md](brain/cells.md); the first is stardust_lpd, the STARDUST insert.
- Code style: [scripture/STYLE_STATE.md](STYLE_STATE.md). Dear ImGui is a submodule at `brain/third_party/imgui`, pinned to v1.92.9.
- First view is the x0x step sequencer: transport bar on top, global position row, hexagon steps (16 per page), track headers that slide open the track properties, view menu at the bottom.
- Screenshots of the running app: write `<VIEW> [<tab>]` (a view's menu name; the tab a number, for CONFIG and MXR), `MIXER FX MIX` or `MIXER FX <track>` (opens that mixer effects page and leaves it open), `SMALL` (the second screen) or `STRIP [<page 0-3>]` (the DSI strip), or lines of `SET <parameter> <value>` (`SET wasp.1.on 1`: sets it, takes no shot) to `~/twonk/screenshot.request` on the core; the app writes `~/twonk/screen.bmp`.
- Options: `--fullscreen`, `--size WxH`, `--play`, `--expand N`, `--view NAME`, `--screenshot FILE.bmp --frames N`, `--debug-input`.
- **MIDI controllers** (`brain/src/LivePlay.cpp`): any connected input that sends notes plays the instrument on screen. Pitch bend, the mod wheel and the other controllers go there too. The keys it holds light up on the keyboard shown, and its bend and mod move the wheels on screen. Every page uses the same keyboard (`brain/src/Widgets/Keyboard.cpp`, the Evolver look). Every keyboard plays C0 to G9; < > at its ends move it an octave. CONFIG > UI > NOTE NAMES puts a name on every key.
  - Where the notes go: the ACID page's 303 or Pro-One (the one last touched), its MC-202 or Wasp, the CHIP slot shown, the DRONE page's drone, SWARM or PARTIALS, the odyssey voice being edited (or the first 1601 row's engine), the CTRLR instance shown. Pages without an instrument (MIX, LOOP...) leave the last one playing. A note's end goes where its start went.
  - On DRUMS the notes play the current kit tab's tracks: the track whose kit note (or MIDI track note) matches, else the tab's tracks in order from C1 (36).
  - Not used for this: ports patched on ROUTING (MIDI THRU), the module ports the core reads itself (odyssey board, Evolvers, CTRLR instances' MIDI IN), and devices with PLAY off in CONFIG > MIDI. PLAY starts on, except for the modules (prophet, Evolver, Teensy...).

## telepathy/ — network jam sessions (C++20 + Asio)

```sh
cmake -S telepathy -B telepathy/build -G Ninja   # the first configure downloads Asio
cmake --build telepathy/build
telepathy/build/telepathy adduser NAME --config telepathy.json
telepathy/build/telepathy serve --config telepathy.json
```

The session server (peers, the shared tempo, the loops they pass round) and the protocol a core or
a VST plugin speaks to it. Unlike the other codebases it needs no container: CMake fetches Asio and
builds with whatever host compiler there is. See [scripture/telepathy.md](telepathy.md), and
[telepathy/include/telepathy/Protocol.hpp](../telepathy/include/telepathy/Protocol.hpp) for the
protocol itself.

## eyes/c2/ — the visualizer's build container (Pi Zero 2 W, older)

```sh
eyes/c2/build.sh                     # cross build -> build/aarch64/twonk
eyes/c2/build.sh host                # native x86_64 build to run on your desktop
eyes/c2/build/host/twonk
eyes/c2/deploy.sh pi@twonk.local [run]
```

- The Debian bookworm container with arm64 multiarch packages matches 64-bit Raspberry Pi OS bookworm, so there is no sysroot to sync. On the Pi you only need `sudo apt install libsdl2-2.0-0`.
- Cross settings live in [eyes/c2/cmake/toolchain-aarch64.cmake](../eyes/c2/cmake/toolchain-aarch64.cmake). To add a library, install `libfoo-dev:arm64` in the [Containerfile](../eyes/c2/Containerfile) and use `pkg_check_modules` in CMake.
- On Raspberry Pi OS Lite (no desktop), SDL uses KMS/DRM directly. `--fullscreen` scales the 1024x600 logical canvas to the attached display (7" HDMI touch panel; touch is handled as SDL finger events, `--debug-input` logs them). If SDL picks the wrong backend, set `SDL_VIDEODRIVER=kmsdrm`.

## limbs/odyssey/ — multitimbral ARP-Odyssey-style synth (RP2350B)

```sh
limbs/odyssey/build.sh                  # Release build -> build/odyssey.uf2
limbs/odyssey/flash.sh atom@twonk   # flash the board attached to the core
```

- Waveshare Core2350B (RP2350B + 8 MB PSRAM), audio out over I2S to a PCM5102; all control arrives over USB from the core (`brain/`). See [scripture/limbs/odyssey.md](limbs/odyssey.md).
- The board appears as a USB-MIDI port (`odyssey synth`) plus a vendor bulk interface for audio-rate modulation, and a picotool reset interface so it can be reflashed over USB without the BOOTSEL button.

## limbs/teensy/ — Teensy 4.0 sound engine (Arduino framework)

The Teensy 4.0 with a PJRC Audio Shield (Rev D, SGTL5000) is twonk's sample/voice engine, replacing the Robertsonics Tsunami. The core sequencer triggers voices over USB (MIDI + serial); the Teensy renders them through the Audio Shield and plays WAV kits from the shield's microSD slot.

```sh
pio run -d limbs/teensy            # build -> limbs/teensy/.pio/build/teensy40/firmware.hex
pio run -d limbs/teensy -t upload  # flash (Teensy in program mode)
pio device monitor           # USB serial debug (115200)
```

- Config is [limbs/teensy/platformio.ini](../limbs/teensy/platformio.ini) (`env:teensy40`, `framework = arduino`). The Teensy Audio and SD libraries ship with the teensy platform.
- The audio graph is sketched in [limbs/teensy/src/audio.cpp](../limbs/teensy/src/audio.cpp), editable in the [Audio System Design Tool](https://www.pjrc.com/teensy/gui/).
- Drum kits are the `.zip` archives in [brain/samples/](../brain/samples/); lay the WAVs onto the Audio Shield microSD card.

## USB names

Every board Twonk builds reports the manufacturer **twonk**. lsusb, `/dev/serial/by-id` and
`/dev/snd/by-id` show them as `usb-twonk_<product>_<serial>`. The product name is what the
core matches on, and ALSA uses it as the card and MIDI client name.

| Board | Firmware | VID:PID | Product |
|---|---|---|---|
| Mixer (Teensy 4.1) | brain/mixer/src/teensy/usb_name.c | 16c0 (Teensy) | twonk mixer |
| Evolver (Teensy 4.0) | limbs/evolver/src/teensy/usb_name.c | 16c0 (Teensy) | Evolver |
| Odyssey (RP2350) | limbs/odyssey/src/UsbDescriptors.cpp | cafe:4005 | odyssey synth |
| Prophet (RP2350) | limbs/prophet/src/UsbDescriptors.cpp | cafe:4006 | prophet VS |
| Teensy test board | limbs/teensy/src/usb_name.c | 16c0 (Teensy) | Teensy MIDI (Teensyduino's default) |

There are two exceptions:

- The XIAO synth's ESP32-C3 shows as Espressif's built-in USB serial/JTAG unit. Its name is
  fixed in the chip.
- Boards still running firmware from before the rename say "groovecan" or "Teensyduino". The
  core accepts those names too.

