# brain/os — the core Pi's operating system, backed up

Everything about the core Pi's OS that is not the stock Raspberry Pi OS image, so the
instrument can be rebuilt on a fresh SD card or moved to another board (a Pi 4 is next).
Taken from the running core with [`../../brain/tools/os-backup.sh`](../../brain/tools/os-backup.sh); run it
again after changing the system and commit the result.

| Where | What |
|---|---|
| `../../brain/os/boot/firmware/` | `config.txt` and `cmdline.txt` (overlays, I2C/SPI, display mode) |
| `etc/` | every package config file that differs from what the package shipped, and every file no package owns |
| `../../brain/os/etc/systemd/system/` | the custom system units: `twonk`, `twonk-blemidi`, `zero2w-rpiboot`, … |
| `../../brain/os/home/atom/` | the user's config: systemd user units, labwc/kanshi, PipeWire/Pulse, VNC |
| `../../brain/os/opt/twonk-blemidi/` | the BLE-MIDI peripheral bridge |
| `../../brain/os/usr/local/` | local scripts (`zero-reset`, …); compiled tools are listed, not kept |
| `inventory/` | packages, users and groups, enabled units, and every device: USB, ALSA/MIDI, I2C, SPI, GPIO, input, display, network, kernel modules, firmware config |
| [`restore.sh`](restore.sh) | puts the twonk parts back on a fresh Pi OS (dry run unless `--apply`) |
| [`edid/`](edid/) | the EDID for the 21" monitor on HDMI1, which sends none: CEA 1080p60 with an HDMI block ([`make_edid.py`](../../brain/os/edid/make_edid.py)), loaded with `drm.edid_firmware=` |

**Secrets and user data are in here too** - the repo is private: `secrets/` holds the
Wi-Fi connections (including the `zero2w` USB link), SSH host keys and `authorized_keys`,
the wayvnc and snakeoil TLS keys, the VNC password, cloud-init `user-data` and the shadow
files; `userdata/` holds twonk's sessions, autosaves, `settings.conf` and `prefs.conf`,
and the compiled tools from `/usr/local/bin`. The same backup is also kept as one archive
on the build server, `~/twonk-backups/twonk-os-<date>.tar.gz`.

Taken on 2026-11-26 from a **Raspberry Pi 4 Model B Rev 1.4**, Debian 13 (trixie),
kernel 6.18.60+rpt-rpi-v8, aarch64, booting from a USB SSD - after the SD card failed and the
system was rebuilt with `restore.sh`. (The earlier backups, from the Pi 3 B+, are on the build
server as `twonk-os-20261114/15.tar.gz`.)

## What is connected, and how twonk uses it

| Device | Path / address | Used by | Notes |
|---|---|---|---|
| Touch panel QDtech MPI5001 (5", 800×480 HDMI) | HDMI-A-1; touch `/dev/input/event0` | the app (SDL KMS/DRM, finger events) | mode forced in `cmdline.txt`: `video=HDMI-A-1:800x480M@60`. No software backlight: no `/sys/class/backlight`, DDC/CI not implemented by the panel |
| Audio: Burr-Brown/TI PCM2902 "USB Audio CODEC" | ALSA card `CODEC` (number varies) | engine output and input | the engine falls back to it when ALSA's default (card 0) is a MIDI-only device |
| odyssey synth board (RP2350) | USB `cafe:4005`; ALSA seq client `odyssey synth` | `OdysseyLink`: notes, SysEx params, telemetry on ch 16 | flashed with `picotool` (`odyssey/flash.sh`) |
| Teensy (sound engine) | USB `16c0:0489` "Teensy MIDI" | MIDI | was not enumerating at the time of the backup |
| Pi Zero 2 W (visualizer) | USB gadget `1d6b:0104`; network `usb0` 10.55.0.1/24 (Zero 10.55.0.2) | OSC to `10.55.0.2:8000` (`TWONK_OSC_TARGET`) | booted over USB by `zero2w-rpiboot.service` from `/srv/zero2w/boot`; NM connection `zero2w` |
| Adafruit NeoSlider (seesaw, ATtiny817) | I2C bus 1, **0x30** | SETTINGS > CONTROL (`ControlProbe`, thread `hui-i2c`) | seesaw product 5295; slider on seesaw ADC pin 18 |
| ADS1115 ADC | I2C bus 1, **0x48**; IIO `iio:device0` (`ti-ads1015`) | CONTROL and MOD: joystick on **A1..A3**, A0 free | overlay `ads1115,addr=0x48`. The driver starts at ±2.048 V, short of a 3.3 V joystick: SETTINGS > CONTROL > RANGE sets ±4.096 V (kept in `prefs.conf`, re-applied at each start), which `../../brain/os/etc/udev/rules.d/90-twonk-ads1115.rules` lets the `i2c` group do. Each input's usable MIN/MAX is calibrated there too |
| Waveshare High-Precision AD/DA board | SPI0 `/dev/spidev0.0` | CONTROL (`hui-spi-in`, `hui-dac-out`) | ADS1256: CS **GPIO22**, DRDY **GPIO17**, RESET GPIO18; DAC8532: CS **GPIO23** |
| MCP23017 on the IO HAT | I2C bus 1, **0x21** | `/usr/local/sbin/zero-reset` (Zero RUN pad on GPB0) | **not answering at the time of the backup** — check the IO HAT is fitted |
| Wi-Fi / Bluetooth | `wlan0`; `hciuart` | `twonk-blemidi` advertises BLE-MIDI and bridges to ALSA | |

`config.txt` changes worth knowing: `dtparam=i2c_arm=on,i2c_baudrate=400000`,
`dtparam=spi=on`, `dtparam=audio=off`, `dtoverlay=vc4-kms-v3d`,
`dtoverlay=ads1115,addr=0x48`. The heartbeat LED overlay on GPIO23 is commented out:
GPIO23 is the DAC8532's chip select.

## Not part of twonk

The Pi ran a camera / acoustic project before, and its pieces are still installed but
**disabled**: `motion` (+ `/etc/motion`), `catframes`, `ustreamer@`, `destructor` and its
start/stop timers, the `make_timelapse.sh` cron job in root's crontab, lighttpd, CUPS,
TigerVNC and RealVNC. They are backed up all the same; leave them out of a new core.

## Moving to a Pi 4

The Pi 4 runs the same arm64 Raspberry Pi OS, so the packages and the app binary carry
over. What changes:

- **USB is far better.** The Pi 3's `dwc_otg` controller dropped MIDI transfers under load
  (`FIQ ... Data may have been lost` in `dmesg`); the Pi 4's VL805 xHCI controller does
  not have that problem. Its Ethernet is not on USB either.
- **`config.txt`:** the `[all]` settings carry over. Add `[pi4]` sections only if a setting
  should differ. `arm_boost=1` already applies to the Pi 4.
- **HDMI:** the Pi 4 has two micro-HDMI ports; use HDMI0 (next to USB-C), which is still
  `HDMI-A-1` for `video=` in `cmdline.txt`.
- **GPIO:** still `/dev/gpiochip0` on a Pi 4, so `ControlProbe` needs no change (a Pi 5
  would be `gpiochip4` and its own I2C/SPI numbering).
- **I2C bus 1 and SPI0** are on the same header pins; the HAT wiring is unchanged.
- **Power:** the Pi 4 wants a 5 V 3 A supply; under-voltage drops USB devices, which the
  app recovers from, but the audio interface stops while it does.
- **cmdline.txt:** take the new card's own `root=PARTUUID=…`, then add the
  `video=HDMI-A-1:800x480M@60` and the other options from here.

## Restoring

```sh
# on a fresh Raspberry Pi OS (trixie, arm64), user atom:
git clone <repo> && cd twonk/core/os
sudo ./restore.sh            # shows what it would do
sudo ./restore.sh --apply    # does it
# then, from the build server: brain/build.sh deploy atom@<new-core>  and  install-service
# then copy the Wi-Fi connections from secrets/ and the sessions from userdata/ (see restore.sh)
```
