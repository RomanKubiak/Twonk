# groovecan

Separate codebases, each with its own pinned build environment:

| Dir | Target | Toolchain | Output |
|-----|--------|-----------|--------|
| [core/](core/) | Raspberry Pi 3B+, 64-bit Raspberry Pi OS (trixie) | aarch64-linux-gnu-g++ 14, SDL 2.32, Dear ImGui 1.92.9 | `core/build/aarch64/groovecan` |
| [zero2w/](zero2w/) | Raspberry Pi Zero 2 W, 64-bit Raspberry Pi OS (bookworm) | aarch64-linux-gnu-gcc 12, SDL 2.26 | `zero2w/build/aarch64/groovecan` |
| [teensy/](teensy/) | Teensy 4.0 + Audio Shield (SGTL5000), the sound engine | PlatformIO, Arduino framework (`board = teensy40`) | `teensy/.pio/build/teensy40/firmware.hex` |
| [odyssey/](odyssey/) | Waveshare Core2350B (RP2350B + 8 MB PSRAM) + PCM5102 I2S DAC, a multitimbral ARP-Odyssey-style synth | C++17, Pico C SDK 2.1.1 + TinyUSB, arm-none-eabi-gcc 12 | `odyssey/build/odyssey.uf2` |
| [evolver/](evolver/) | Teensy 4.1 + audio shield Rev D, a DSI Evolver simulation that poly-chains with the hardware | C++17, PlatformIO + Teensy audio library | `evolver/.pio/build/teensy41/firmware.hex` |

The `podman`-based codebases (`core/`, `zero2w/`, `odyssey/`) need only `podman` on the host; the first build of each image downloads its toolchain and takes a few minutes. The `teensy/` and `evolver/` sound engines build with [PlatformIO](https://platformio.org/) instead.

[mangler/](mangler/) is a git submodule (its own repo); run `git submodule update --init --recursive` after cloning.

## core/ — touch UI on the Pi 3B (C++17, SDL2 + Dear ImGui)

```sh
core/build.sh                          # cross build -> build/aarch64/groovecan (+ fonts/)
core/build.sh host                     # native build to run on the desktop
core/build.sh screenshot --play        # headless render -> core/build/screenshot.png
core/build.sh deploy atom@groovecan run   # copy to ~/groovecan on the 3B, run fullscreen on KMS/DRM
core/build.sh install-service atom@groovecan   # start the app at boot (groovecan.service)
```

- Code style: [STYLE_STATE.md](STYLE_STATE.md). Dear ImGui is a submodule at `core/third_party/imgui`, pinned to v1.92.9.
- First view is the x0x step sequencer: transport bar on top, global position row, hexagon steps (16 per page), track headers that slide open the track properties, view menu at the bottom.
- Options: `--fullscreen`, `--size WxH`, `--play`, `--expand N`, `--view NAME`, `--screenshot FILE.bmp --frames N`, `--debug-input`.
- **MIDI controllers** (`core/src/LivePlay.cpp`): any connected input that sends notes plays the instrument on screen. Pitch bend, the mod wheel and the other controllers go there too. The keys it holds light up on the keyboard shown, and its bend and mod move the wheels on screen. Every page uses the same keyboard (`core/src/Widgets/Keyboard.cpp`, the Evolver look). Every keyboard plays C0 to G9; < > at its ends move it an octave. CONFIG > UI > NOTE NAMES puts a name on every key.
  - Where the notes go: the ACID page's 303 or Pro-One (the one last touched), its MC-202 or Wasp, the CHIP slot shown, the DRONE page's drone, SWARM or PARTIALS, the odyssey voice being edited (or the first 1601 row's engine), the CTRLR instance shown. Pages without an instrument (MIX, LOOP...) leave the last one playing. A note's end goes where its start went.
  - On DRUMS the notes play the current kit tab's tracks: the track whose kit note (or MIDI track note) matches, else the tab's tracks in order from C1 (36).
  - Not used for this: ports patched on ROUTING (MIDI THRU), the module ports the core reads itself (odyssey board, Evolvers, CTRLR instances' MIDI IN), and devices with PLAY off in CONFIG > MIDI. PLAY starts on, except for the modules (prophet, Evolver, Teensy...).

## zero2w/ — Linux SDL2 app for the Pi Zero 2 W

```sh
zero2w/build.sh                     # cross build -> build/aarch64/groovecan
zero2w/build.sh host                # native x86_64 build to run on your desktop
zero2w/build/host/groovecan
zero2w/deploy.sh pi@groovecan.local [run]
```

- The Debian bookworm container with arm64 multiarch packages matches 64-bit Raspberry Pi OS bookworm, so there is no sysroot to sync. On the Pi you only need `sudo apt install libsdl2-2.0-0`.
- Cross settings live in [zero2w/cmake/toolchain-aarch64.cmake](zero2w/cmake/toolchain-aarch64.cmake). To add a library, install `libfoo-dev:arm64` in the [Containerfile](zero2w/Containerfile) and use `pkg_check_modules` in CMake.
- On Raspberry Pi OS Lite (no desktop), SDL uses KMS/DRM directly. `--fullscreen` scales the 1024x600 logical canvas to the attached display (7" HDMI touch panel; touch is handled as SDL finger events, `--debug-input` logs them). If SDL picks the wrong backend, set `SDL_VIDEODRIVER=kmsdrm`.

## odyssey/ — multitimbral ARP-Odyssey-style synth (RP2350B)

```sh
odyssey/build.sh                  # Release build -> build/odyssey.uf2
odyssey/flash.sh atom@groovecan   # flash the board attached to the 3B
```

- Waveshare Core2350B (RP2350B + 8 MB PSRAM), audio out over I2S to a PCM5102; all control arrives over USB from `core/`. See [odyssey/README.md](odyssey/README.md).
- The board appears as a USB-MIDI port (`odyssey synth`) plus a vendor bulk interface for audio-rate modulation, and a picotool reset interface so it can be reflashed over USB without the BOOTSEL button.

## teensy/ — Teensy 4.0 sound engine (Arduino framework)

The Teensy 4.0 with a PJRC Audio Shield (Rev D, SGTL5000) is groovecan's sample/voice engine, replacing the Robertsonics Tsunami. The core sequencer triggers voices over USB (MIDI + serial); the Teensy renders them through the Audio Shield and plays WAV kits from the shield's microSD slot.

```sh
pio run -d teensy            # build -> teensy/.pio/build/teensy40/firmware.hex
pio run -d teensy -t upload  # flash (Teensy in program mode)
pio device monitor           # USB serial debug (115200)
```

- See [teensy/README.md](teensy/README.md). Config is [teensy/platformio.ini](teensy/platformio.ini) (`env:teensy40`, `framework = arduino`). The Teensy Audio and SD libraries ship with the teensy platform.
- The audio graph is sketched in [teensy/src/audio.cpp](teensy/src/audio.cpp), editable in the [Audio System Design Tool](https://www.pjrc.com/teensy/gui/).
- Drum kits are the `.zip` archives in [samples/](samples/); lay the WAVs onto the Audio Shield microSD card.
