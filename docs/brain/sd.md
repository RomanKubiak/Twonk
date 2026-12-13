# brain/sd: the core's own OS image (Buildroot, Raspberry Pi 4)

A small Buildroot system with twonk on it, built on the build server. It replaces the
Raspberry Pi OS install that brain/os backed up. One image boots two ways:

- **SD card**: `images/twonk-core-sdcard.img`, or the compressed
  `images/twonk-core-sdcard.img.xz` (about 140 MB).
- **USB SSD**: the same image. The root is found by `PARTUUID=6763616e-02`, the image's fixed
  disk signature, so it works on any disk.
## What is in it

| | |
|---|---|
| Kernel | Raspberry Pi `rpi-7.3.y` (7.3.7), `bcm2711_defconfig` plus [../../brain/sd/board/linux.fragment](../../brain/sd/board/linux.fragment): **PREEMPT_RT**, HZ 1000, Ethernet (GENET) built in, USB gadget (UAC2, MIDI), USB audio and MIDI, ADS1115, UVC, Bluetooth UART, sysrq. The device-tree overlays are built from the same kernel. |
| Toolchain | Bootlin aarch64 glibc bleeding-edge (GCC 15, kernel headers 5.15: the app uses the GPIO v2 interface) |
| Init | systemd, with networkd, resolved, timesyncd |
| Graphics | Mesa V3D/VC4 (GBM, EGL, GLES) and SDL2 KMSDRM. The display setup matches the old system: 800x480 on HDMI-A-1, EDID firmware on HDMI-A-2. |
| Audio and MIDI | ALSA (`default` = hw:CODEC, as in brain/os), libsndfile, FLAC/Vorbis/Opus |
| Streaming | ffmpeg (GPL) with x264, GnuTLS, CA certificates |
| twonk | Built from this working tree, installed in `/home/atom/twonk` with fonts, roms, ctrlr6 and packs. Runs from `core/twonk.service`. |
| Services | USB gadget, BLE-MIDI bridge (Bluetooth stays on), `zero2w-rpiboot` (only if the Zero's files are present), first-boot root grow, sshd, wpa_supplicant |
| Tools | teensy_loader_cli, rpiboot, picotool, i2c-tools, gpiod tools, htop, rsync, parted |

From the private repo's `brain/os/secrets`, post-build adds:
- the SSH host keys;
- `authorized_keys` for atom and root;
- atom's password;
- the Wi-Fi networks NetworkManager knew, converted for wpa_supplicant.

The build also works without those files. atom has passwordless sudo.

## Build

On the build server (`atom@192.168.41.1`):

```
cd ~/Documents/DipTrace/Projects/Twonk/core/sd
./sd.sh                 # first run: a few hours
```

- Everything runs in a podman container (`Containerfile`).
- The Buildroot checkout is the Zero's submodule (`eyes/c2/buildroot`), and the downloads are
  shared with it (`eyes/c2/build/dl`).
- The build tree is 10-15 GB, so it lives at `/data/devel/twonk-br/core-sd`. Set `OUT=` to
  move it.
- Results go to `images/`, which is not in git: the SD image and `SHA256SUMS`.
- The app is rebuilt from the working tree on every `./sd.sh`. To rebuild only it, use
  `./sd.sh twonk-rebuild && ./sd.sh`.
- Other targets: `./sd.sh menuconfig`, `linux-menuconfig`, `savedefconfig` (writes
  `../../brain/sd/configs/twonk_core_rpi4_defconfig`), `shell`.
- If the Zero's image has been built (`eyes/c2/build/os/images/rpiboot`), its boot files go into
  `/srv/zero2w/boot` and the core boots the Zero over USB, as before.

## SD card or SSD

On the server, with the card or SSD in this machine:

```
./sd.sh flash /dev/sdX
```

The script asks before writing. From Windows, write
`Y:\Documents\DipTrace\Projects\Twonk\core\sd\images\twonk-core-sdcard.img.xz`
with Raspberry Pi Imager ("Use custom"; skip its OS customisation, the image has its own
settings) or balenaEtcher. Both take the `.xz` as it is. `SHA256SUMS` has the checksums.

The card is laid out as:
- a 256 MB FAT boot partition, label `GCBOOT`, starting at 4 MiB;
- a 1.5 GB ext4 root, aligned to 4 MiB.

Any card of 2 GB or more works.

On first boot the root partition grows to fill the card (`twonk-growfs`, once). The Pi 4
EEPROM on the core currently has `BOOT_ORDER=0xf41`: USB first, then SD.

## RT kernel notes

- Mainline PREEMPT_RT, enabled in the fragment (it needs `CONFIG_EXPERT`).
- The Raspberry Pi OS install already ran 6.18-rt on this core, so the audio engine's threads
  behave as before.
- To check it: `uname -v` shows `PREEMPT_RT`.
- Interrupts run as threads at SCHED_FIFO 50, below the app's audio threads (70-80; see
  `brain/include/Realtime.hpp`). The USB controllers' threads must sit above those, or the audio
  threads preempt them and isochronous packets are lost. `twonk.service` raises the host
  controller's thread (`irq/*-xhci_hcd`: every USB device) to 90, and `twonk-gadget.service`
  raises the gadget's (`fe980000.usb`) to 85. Without the xHCI one, a linked mixer makes both it
  and the US-16x08 stall and reopen every few seconds, video capture drops to about 1 fps and
  usbhid keeps resetting the touch screen. To check: `ps -eo pid,cls,rtprio,comm | grep irq/`.
- To move to another kernel branch, change the commit in `BR2_LINUX_KERNEL_CUSTOM_TARBALL_LOCATION`
  in the defconfig. The overlays follow automatically.
