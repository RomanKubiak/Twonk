# brain/os — the core Pi's operating system, backed up

Everything about the core Pi's OS that is not the stock Raspberry Pi OS image, so the
instrument can be rebuilt on a fresh SD card or moved to another board (a Pi 4 is next).
Taken from the running core with [`../../brain/tools/os-backup.sh`](../../brain/tools/os-backup.sh); run it
again after changing the system and commit the result.

| Where | What |
|---|---|
| `../../brain/os/boot/firmware/` | `config.txt` and `cmdline.txt` (overlays, I2C/SPI, display mode) |
| `etc/` | every package config file that differs from what the package shipped, and every file no package owns |
| `../../brain/os/etc/systemd/system/` | the custom system units: `twonk`, `twonk-blemidi`, `twonk-mixer-console`, … |
| `../../brain/os/home/atom/` | the user's config: systemd user units, labwc/kanshi, PipeWire/Pulse, VNC |
| `../../brain/os/opt/twonk-blemidi/` | the BLE-MIDI peripheral bridge |
| `../../brain/os/usr/local/` | local scripts; compiled tools are listed, not kept |
| `../../brain/os/etc/network/interfaces` | the network: DHCP on `eth0` by ifupdown (dhcpcd), nothing else |
| `inventory/` | packages, users and groups, enabled units, and every device: USB, ALSA/MIDI, I2C, SPI, GPIO, input, display, network, kernel modules, firmware config |
| [`restore.sh`](restore.sh) | puts the twonk parts back on a fresh Pi OS (dry run unless `--apply`) |
| [`edid/`](edid/) | the EDID for the 21" monitor on HDMI1, which sends none: CEA 1080p60 with an HDMI block ([`make_edid.py`](../../brain/os/edid/make_edid.py)), loaded with `drm.edid_firmware=` |

**Secrets and user data are in here too** - the repo is private: `secrets/` holds the
old Wi-Fi connections (unused: Wi-Fi is off), SSH host keys and `authorized_keys`,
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
| Waveshare 8.8" DSI LCD (480×1920, Goodix touch) | DSI-1 (the DISPLAY port) | the app's strip: see [screens.md](screens.md) | off until `brain/build.sh strip-on HOST`; backlight in `/sys/class/backlight`, opened to the `video` group by `90-twonk-backlight.rules` |
| Audio: Burr-Brown/TI PCM2902 "USB Audio CODEC" | ALSA card `CODEC` (number varies) | engine output and input | ALSA's default (`/etc/asound.conf`) points at it by name. The engine opens "default" by that name only: with no device given, miniaudio would quietly try `hw:0,0`, and card 0 is whatever enumerated first (on 2026-12-13 the mixer, on a port of its own, which the engine then took from MixerLink). When "default" does not open (no CODEC plugged in), the engine takes the first card that opens, never the mixer's: the US-16x08 |
| odyssey synth board (RP2350) | USB `cafe:4005`; ALSA seq client `odyssey synth` | `OdysseyLink`: notes, SysEx params, telemetry on ch 16 | flashed with `picotool` (`odyssey/flash.sh`) |
| Teensy (sound engine) | USB `16c0:0489` "Teensy MIDI" | MIDI | was not enumerating at the time of the backup |
| Adafruit NeoSlider (seesaw, ATtiny817) | I2C bus 1, **0x30** | SETTINGS > CONTROL (`ControlProbe`, thread `hui-i2c`) | seesaw product 5295; slider on seesaw ADC pin 18 |
| ADS1115 ADC | I2C bus 1, **0x48**; IIO `iio:device0` (`ti-ads1015`) | CONTROL and MOD: joystick on **A1..A3**, A0 free | overlay `ads1115,addr=0x48`. The driver starts at ±2.048 V, short of a 3.3 V joystick: SETTINGS > CONTROL > RANGE sets ±4.096 V (kept in `prefs.conf`, re-applied at each start), which `../../brain/os/etc/udev/rules.d/90-twonk-ads1115.rules` lets the `i2c` group do. Each input's usable MIN/MAX is calibrated there too |
| SparkFun Grid-EYE (Panasonic AMG8833, 8×8 thermal camera) | I2C bus 1, **0x69** (0x68 with its jumper) | `QwiicDevices`, thread `i2c-qwiic`: the DRONE page's preview and PARTIALS' levels, see [qwiic.md](qwiic.md) | read ten times a second, only while its picture is wanted |
| SparkFun Qwiic Alphanumeric Display (VK16K33) | I2C bus 1, **0x70** | `QwiicDevices`: CPU load, CPU temperature and memory in turn | two seconds each; dark when the app stops |
| Bluetooth controllers | `/dev/input/event*` with bus type 5 | `BtPads` reads them, `Bluetooth` pairs them, see [controllers.md](controllers.md) | paired on CONFIG > CONTROL > BLUETOOTH |
| Waveshare High-Precision AD/DA board | SPI0 `/dev/spidev0.0` | CONTROL (`hui-spi-in`, `hui-dac-out`) | ADS1256: CS **GPIO22**, DRDY **GPIO17**, RESET GPIO18; DAC8532: CS **GPIO23** |
| MCP23017 on the IO HAT | I2C bus 1, **0x21** | nothing since the Zero went (it pulled the Zero's RUN pad) | **not answering at the time of the backup** — check the IO HAT is fitted |
| Ethernet | `eth0`, DHCP (192.168.41.184, fixed by MAC on the build server's DHCP) | ifupdown + dhcpcd (`/etc/network/interfaces`, `networking.service`); NetworkManager is purged | |
| Wi-Fi / Bluetooth | Wi-Fi off (`dtoverlay=disable-wifi`); Bluetooth `hciuart` | `twonk-blemidi` advertises BLE-MIDI and bridges to ALSA | Wi-Fi off since 2026-12-13; Bluetooth stays |

`config.txt` changes worth knowing: `dtparam=i2c_arm=on,i2c_baudrate=400000`,
`dtparam=spi=on`, `dtparam=audio=off`, `dtoverlay=vc4-kms-v3d`,
`dtoverlay=ads1115,addr=0x48`. The heartbeat LED overlay on GPIO23 is commented out:
GPIO23 is the DAC8532's chip select.

## Logs

Raspberry Pi OS keeps the journal in RAM (`/usr/lib/systemd/journald.conf.d/40-rpi-volatile-storage.conf`),
so a reboot loses why it happened. `../../brain/os/etc/systemd/journald.conf.d/50-twonk-persistent.conf`
(added 2026-12-13) keeps it in `/var/log/journal`, capped at 200 MB and a month:
`journalctl -b -1` is the run before the last reboot, `journalctl --list-boots` lists them.

`twonk-mixer-console.service` (`brain/build.sh install-mixer-console HOST`) keeps the mixer
Teensy's USB serial console open and copies it to the journal: `journalctl -t mixer`. The
firmware prints a status line every ~5 s (`cpu 51.0% max 63.4%  blocks 144/192 ...`) and,
after a crash or a watchdog reset, the Teensy's CrashReport. Printing the report clears it, so
without something listening when the mixer comes back the reason for a restart is lost. A mixer
that drops off the bus and returns about 7 s later has restarted: its CrashReport (or the lack
of one: a power dip leaves none) is in `journalctl -t mixer` just after the drop.

## The media drive (USB)

`/media/ssd` is mounted by UUID from `/etc/fstab`; the app's MEDIA STORAGE folder is on it. When a
USB drive drops off the bus it comes back under another name (`sda`, then `sdb`), and its old mount
stays on the folder, giving I/O errors, while a program has one of its files open. So that it
comes back by itself (`brain/build.sh install-media HOST`):

- `91-twonk-media.rules` starts `twonk-media.service` each time a disk comes or goes. Its script,
  `/usr/local/sbin/twonk-media`, lets go of a dead mount (`umount -l`) and mounts the drive again as
  fstab says. `journalctl -u twonk-media` lists every time it happened.
- The app looks at the folder every second (`MediaWatch`). While the drive is away, sessions,
  autosaves and new drum packs go to the app's data folder on the SD card, and kits chosen are read
  from the copy beside the program; the ones playing are in memory. The state is saved there at once,
  with any named save the drive did not take.
- Once the drive has stayed for three seconds the app goes back to it: the state on the screen is
  saved there, and named sessions and drum packs saved meanwhile are copied to it (one whose name is
  taken gets `-2`). If the app was started without the drive and nothing was changed or played, the
  last session on the drive is opened instead.

Loops and racks saved while it was away stay in the data folder's `loops/`. The drive's enclosure is
an RTL9210B (`0bda:9210`) in a USB 3 port. On 2026-12-21 it dropped off twice, once together with the
hubs: `journalctl -k | grep "USB disconnect"`.

## The big monitor's touch

The touch controller in the big monitor (Melfas LGD AIT, `1fd2:5101`, full-speed, port 4 of the
monitor's own VIA 2811 hub, under the VIA 2817 at `1-1.2`) dies when the MS2109 HDMI grabber
(`1-1.2.3`) starts streaming. The app opens the grabber about 4 s after it starts; within a
second the controller gets protocol errors (`-71`), usbhid resets it, and it comes back
enumerated but silent. The audio streams stall and reopen at the same moment. Tested 2026-12-13:

| | touch after the app starts |
|---|---|
| grabber plugged in | reset at the grabber's start, then silent |
| grabber unplugged | works, no resets, no audio stall |

While the grabber streams, nothing revives the touch: not cutting its port's power (the 2811
switches per port), not the monitor hub's power at the 2817 (`uhubctl -l 1-1.2 -p 4 -a cycle`),
not a driver rebind. With the grabber's stream stopped, any of those, or a replug, brings it
back. The monitor's hub is single-TT but holds only the touch, so a multi-TT hub would not help:
the trouble is the Pi 4's one USB controller (the VL805) re-planning its periodic schedule when
the grabber's large isochronous stream starts. Keep the grabber unplugged when the touch
matters; a board with separate USB controllers or its own HDMI input avoids it.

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
# then copy the sessions from userdata/ (see restore.sh)
```
