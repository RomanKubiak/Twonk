# groovecan

Two separate codebases, each with its own pinned podman build environment:

| Dir | Target | Toolchain | Output |
|-----|--------|-----------|--------|
| [pico/](pico/) | RP2040 + 16 MB flash | Pico C SDK 2.1.1, arm-none-eabi-gcc 12 | `pico/build/groovecan.uf2` |
| [zero2w/](zero2w/) | Raspberry Pi Zero 2 W, 64-bit Raspberry Pi OS (bookworm) | aarch64-linux-gnu-gcc 12, SDL 2.26 | `zero2w/build/aarch64/groovecan` |

Only `podman` is needed on the host. The first build of each image downloads its toolchain and takes a few minutes.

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
