# groovecan

Separate codebases, each with its own pinned build environment:

| Dir | Target | Toolchain | Output |
|-----|--------|-----------|--------|
| [pico/](pico/) | RP2040 + 16 MB flash | Pico C SDK 2.1.1, arm-none-eabi-gcc 12 | `pico/build/groovecan.uf2` |
| [core/](core/) | Raspberry Pi 3B+, 64-bit Raspberry Pi OS (trixie) | aarch64-linux-gnu-g++ 14, SDL 2.32, Dear ImGui 1.92.9 | `core/build/aarch64/groovecan` |
| [zero2w/](zero2w/) | Raspberry Pi Zero 2 W, 64-bit Raspberry Pi OS (bookworm) | aarch64-linux-gnu-gcc 12, SDL 2.26 | `zero2w/build/aarch64/groovecan` |
| [teensy/](teensy/) | Teensy 4.0 + Audio Shield (SGTL5000), the sound engine | PlatformIO, Arduino framework (`board = teensy40`) | `teensy/.pio/build/teensy40/firmware.hex` |

The `podman`-based codebases (`pico/`, `core/`, `zero2w/`) need only `podman` on the host; the first build of each image downloads its toolchain and takes a few minutes. The `teensy/` sound engine builds with [PlatformIO](https://platformio.org/) instead.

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

## pico/ — RP2040 firmware

```sh
pico/build.sh           # Release build -> build/groovecan.uf2
pico/build.sh debug
pico/build.sh shell     # shell inside the build container
pico/flash.sh           # board in BOOTSEL mode: picotool if installed, else copy to RPI-RP2
```

- Board definition: [pico/boards/groovecan_rp2040.h](pico/boards/groovecan_rp2040.h). It sets 16 MB flash (`PICO_FLASH_SIZE_BYTES`), the W25Q080 boot2 (fits W25Q128 and compatibles), and the default UART/I2C/SPI/LED pins. Edit the pins to match the real hardware.
- stdio goes to USB CDC and UART0 (GP0/GP1).
- The SDK version is pinned in [pico/Containerfile](pico/Containerfile) (`PICO_SDK_TAG`, `PICOTOOL_TAG`). After changing it, run `pico/build.sh image`.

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
