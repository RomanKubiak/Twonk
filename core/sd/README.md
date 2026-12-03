# core/sd: the core's own OS image (Buildroot, Raspberry Pi 4)

A small Buildroot system with groovecan on it, built on the build server. It replaces the
Raspberry Pi OS install that core/os backed up. One build boots three ways:

- **SD card**: `images/groovecan-core-sdcard.img`, or the compressed
  `images/groovecan-core-sdcard.img.xz` (about 140 MB).
- **USB SSD**: the same image. The root is found by `PARTUUID=6763616e-02`, the image's fixed
  disk signature, so it works on any disk.
- **Network**: `images/netboot/` served over TFTP, plus `images/rootfs.tar` unpacked into an
  NFS export.

## What is in it

| | |
|---|---|
| Kernel | Raspberry Pi `rpi-7.3.y` (7.3.7), `bcm2711_defconfig` plus [board/linux.fragment](board/linux.fragment): **PREEMPT_RT**, HZ 1000, network boot built in (GENET, IP autoconfig, NFS root), USB gadget (UAC2, MIDI), USB audio and MIDI, ADS1115, UVC, Bluetooth UART, sysrq. The device-tree overlays are built from the same kernel. |
| Toolchain | Bootlin aarch64 glibc bleeding-edge (GCC 15, kernel headers 5.15: the app uses the GPIO v2 interface) |
| Init | systemd, with networkd, resolved, timesyncd |
| Graphics | Mesa V3D/VC4 (GBM, EGL, GLES) and SDL2 KMSDRM. The display setup matches the old system: 800x480 on HDMI-A-1, EDID firmware on HDMI-A-2. |
| Audio and MIDI | ALSA (`default` = hw:CODEC, as in core/os), libsndfile, FLAC/Vorbis/Opus |
| Streaming | ffmpeg (GPL) with x264, GnuTLS, CA certificates |
| groovecan | Built from this working tree, installed in `/home/atom/groovecan` with fonts, roms, ctrlr6 and packs. Runs from `core/groovecan.service`. |
| Services | USB gadget, BLE-MIDI bridge (Bluetooth stays on), `zero2w-rpiboot` (only if the Zero's files are present), first-boot root grow, sshd, wpa_supplicant |
| Tools | teensy_loader_cli, rpiboot, picotool, i2c-tools, gpiod tools, htop, rsync, parted |

From the private repo's `core/os/secrets`, post-build adds:
- the SSH host keys;
- `authorized_keys` for atom and root;
- atom's password;
- the Wi-Fi networks NetworkManager knew, converted for wpa_supplicant.

The build also works without those files. atom has passwordless sudo.

## Build

On the build server (`atom@192.168.41.1`):

```
cd ~/Documents/DipTrace/Projects/groovecan/core/sd
./sd.sh                 # first run: a few hours
```

- Everything runs in a podman container (`Containerfile`).
- The Buildroot checkout is the Zero's submodule (`zero2w/buildroot`), and the downloads are
  shared with it (`zero2w/build/dl`).
- The build tree is 10-15 GB, so it lives at `/data/devel/groovecan-br/core-sd`. Set `OUT=` to
  move it.
- Results go to `images/`, which is not in git: the SD image, `netboot/`, `rootfs.tar` and
  `SHA256SUMS`.
- The app is rebuilt from the working tree on every `./sd.sh`. To rebuild only it, use
  `./sd.sh groovecan-rebuild && ./sd.sh`.
- Other targets: `./sd.sh menuconfig`, `linux-menuconfig`, `savedefconfig` (writes
  `configs/groovecan_core_rpi4_defconfig`), `shell`.
- If the Zero's image has been built (`zero2w/build/os/images/rpiboot`), its boot files go into
  `/srv/zero2w/boot` and the core boots the Zero over USB, as before.

## SD card or SSD

On the server, with the card or SSD in this machine:

```
./sd.sh flash /dev/sdX
```

The script asks before writing. From Windows, write
`Y:\Documents\DipTrace\Projects\groovecan\core\sd\images\groovecan-core-sdcard.img.xz`
with Raspberry Pi Imager ("Use custom"; skip its OS customisation, the image has its own
settings) or balenaEtcher. Both take the `.xz` as it is. `SHA256SUMS` has the checksums.

The card is laid out as:
- a 256 MB FAT boot partition, label `GCBOOT`, starting at 4 MiB;
- a 1.5 GB ext4 root, aligned to 4 MiB.

Any card of 2 GB or more works.

On first boot the root partition grows to fill the card (`groovecan-growfs`, once). The Pi 4
EEPROM on the core currently has `BOOT_ORDER=0xf41`: USB first, then SD.

## Network boot

The core gets its boot files over TFTP and mounts its root over NFS from the build server.
`cmdline.txt` in `netboot/` points at `192.168.41.1:/srv/groovecan-core/rootfs`. To change that,
build with `NETBOOT_SERVER=` and `NETBOOT_ROOT=` set.

On an NFS root:
- eth0 is left alone by networkd (the kernel already configured it);
- the root is not grown.

Wi-Fi, Bluetooth and the USB gadget work as usual.

### Server setup (once, on 192.168.41.1)

**Done on 2026-12-03.** Every change is a separate file, so the existing setup was left as it
was. Backups: `/etc/dhcp/dhcpd.conf.bak-20261203` and `/etc/exports.bak-20261203`.

1. **DHCP** (isc-dhcp-server, the LAN's DHCP server):
   - [board/netboot/dhcpd-groovecan.conf](board/netboot/dhcpd-groovecan.conf) is installed as
     `/etc/dhcp/groovecan-core.conf`.
   - The only change to `dhcpd.conf` is an `include` line at the end.
   - The entry has the core Pi 4's MAC `e4:5f:01:1b:d7:60`, fixed at .184, with the PXE options
     the Pi 4's bootloader wants.
   - The old `host groovecan` entry (the Pi 3) is untouched.
   - After a change, run `dhcpd -t -4 -cf /etc/dhcp/dhcpd.conf` before
     `systemctl restart isc-dhcp-server`.
2. **TFTP**: tftpd-hpa, a separate service, so dnsmasq, which serves the LAN's DNS, was not
   touched.
   - Systemd drop-ins point it at `/srv/groovecan-core/tftp` and listen on 192.168.41.1:69 only:
     [tftpd-hpa.service.conf](board/netboot/tftpd-hpa.service.conf) and
     [tftpd-hpa.socket.conf](board/netboot/tftpd-hpa.socket.conf), installed under
     `/etc/systemd/system/tftpd-hpa.{service,socket}.d/groovecan-core.conf`.
3. **NFS**: nfs-kernel-server, **NFSv4 only**.
   - rpcbind stays masked on this host, as it was.
   - nfsd listens on 192.168.41.1 only:
     [nfs-groovecan-core.conf](board/netboot/nfs-groovecan-core.conf) is installed as
     `/etc/nfs.conf.d/groovecan-core.conf`.
   - The export is [board/netboot/exports](board/netboot/exports), installed as
     `/etc/exports.d/groovecan-core.exports`.
   - The core mounts its root with `vers=4.1`.
4. **Files**: run `SERIAL=8f79324b ./sd.sh netboot` after every build.
   - This fills `/srv/groovecan-core/tftp` and `/srv/groovecan-core/rootfs`.
   - What the core keeps survives an update: sessions and settings, the first-boot marker, the
     journal and the machine-id.
   - `SERIAL` adds the `8f79324b/` directory the bootloader asks for first.

### On the Pi 4 (once)

Add network boot to the EEPROM boot order. The digits are tried right to left: 1 = SD,
4 = USB, 2 = network, f = start again.

- `0xf241`: SD, then USB, then network. With no card or SSD in, it boots from the network.
  Recommended.
- `0xf412`: network first.

To set it from the current Raspberry Pi OS:

```
sudo rpi-eeprom-config --edit      # BOOT_ORDER=0xf241
sudo reboot
```

To set it from the Buildroot image, which has no rpi-eeprom tools: boot Raspberry Pi OS once,
or write a bootloader-config card with Raspberry Pi Imager ("Misc utility images").

## RT kernel notes

- Mainline PREEMPT_RT, enabled in the fragment (it needs `CONFIG_EXPERT`).
- The Raspberry Pi OS install already ran 6.18-rt on this core, so the audio engine's threads
  behave as before.
- To check it: `uname -v` shows `PREEMPT_RT`.
- To move to another kernel branch, change the commit in `BR2_LINUX_KERNEL_CUSTOM_TARBALL_LOCATION`
  in the defconfig. The overlays follow automatically.
