#!/usr/bin/env bash
# Put the twonk parts of the core's OS back on a fresh Raspberry Pi OS (trixie, arm64).
#
#   sudo ./restore.sh            dry run: print what would change
#   sudo ./restore.sh --apply    do it
#
# Only what the instrument needs is restored. The disabled leftovers of the camera project
# (motion, catframes, destructor, the timelapse cron job) are left out on purpose; take
# them from etc/ and inventory/ by hand if wanted. Secrets (SSH keys) and the
# sessions are in secrets/ and userdata/ beside this script; they are copied by hand.
set -euo pipefail

APPLY=0
[ "${1:-}" = "--apply" ] && APPLY=1
[ "$(id -u)" = 0 ] || { echo "run with sudo" >&2; exit 1; }
HERE=$(cd "$(dirname "$0")" && pwd)
USER_NAME=${SUDO_USER:-atom}
HOME_DIR=$(getent passwd "$USER_NAME" | cut -d: -f6)

run() { echo "+ $*"; [ $APPLY = 1 ] && "$@"; return 0; }
put() {   # copy a backed-up file to its place, keeping a .pre-restore copy of what was there
    local src=$HERE/$1 dst=$2
    [ -e "$src" ] || { echo "  (missing in backup: $1)"; return 0; }
    if [ -e "$dst" ] && cmp -s "$src" "$dst"; then echo "  same: $dst"; return 0; fi
    [ -e "$dst" ] && run cp -a "$dst" "$dst.pre-restore"
    run mkdir -p "$(dirname "$dst")"
    run cp -a "$src" "$dst"
}

echo "== packages the instrument needs"
# the subset of inventory/packages-manual.txt twonk uses; the full list is there
PKGS="i2c-tools gpiod python3-libgpiod python3-spidev python3-smbus2 python3-rtmidi python3-dbus
      bluez pi-bluetooth picotool teensy-loader-cli uhubctl rsync sox libasound2-dev ifupdown
      libsdl2-2.0-0 libegl1 libegl-mesa0 libgbm1 libgles2 libgl1-mesa-dri mesa-libgallium systemd-coredump
      g++ faust bluez-alsa-utils libasound2-plugin-bluez"
# (g++ and faust: for Faust modules of one's own in the 99€ rack)
# (a Lite image has no Mesa: SDL then fails with "EGL not initialized" - it loads EGL at run time,
#  so ldd on the app does not show it)
run apt-get update
run apt-get install -y --no-install-recommends $PKGS

echo "== network: DHCP on the Ethernet by ifupdown (dhcpcd), no NetworkManager, Wi-Fi off"
# ifupdown runs dhcpcd (dhcpcd-base, in the image); the address is the DHCP server's for the MAC.
# Switching over SSH: run it from the console, or reboot after - an ifup started from a throwaway
# unit (systemd-run) loses its dhcpcd, and the address with it, when that unit ends.
put etc/network/interfaces /etc/network/interfaces
run systemctl enable networking.service
run apt-get purge -y network-manager network-manager-l10n raspberrypi-net-mods rpi-usb-gadget

echo "== Wi-Fi country (a fresh image keeps Wi-Fi and Bluetooth rfkill-blocked until it is set;
#    the BLE-MIDI bridge fails with org.bluez.Error.Failed while blocked). Wi-Fi itself is
#    switched off by dtoverlay=disable-wifi below; Bluetooth stays."
run raspi-config nonint do_wifi_country PL

echo "== avahi off, as it was"
run systemctl disable --now avahi-daemon.service avahi-daemon.socket

echo "== groups"
for g in i2c spi gpio audio video input render plugdev dialout; do
    getent group "$g" >/dev/null && run usermod -aG "$g" "$USER_NAME"
done

echo "== boot config (the [all] lines of the backup; merge any board-specific lines by hand)"
CFG=/boot/firmware/config.txt
for line in "dtparam=i2c_arm=on,i2c_baudrate=400000" "dtparam=spi=on" "dtparam=audio=off" \
            "dtoverlay=ads1115,addr=0x48" "disable_splash=1" "boot_delay=0" "dtoverlay=disable-wifi"; do
    grep -qxF "$line" "$CFG" || { echo "+ add to $CFG: $line"; [ $APPLY = 1 ] && echo "$line" >> "$CFG"; }
done
grep -q "video=HDMI-A-1:800x480M@60" /boot/firmware/cmdline.txt \
    || echo "  cmdline.txt: append  video=HDMI-A-1:800x480M@60  (keep this card's own root=PARTUUID)"
# the 21" monitor on HDMI1 sends no EDID and no hotplug: KMS calls the port disconnected. A forced
# video=HDMI-A-2:1920x1080@60D gets GTF timings ("signal out of range"); an EDID with the CEA
# 1080p60 timing and an HDMI block (edid/make_edid.py) gives the standard mode and the right range.
run install -D -m 644 "$HERE/edid/twonk-1080p.bin" /lib/firmware/edid/twonk-1080p.bin
grep -q "drm.edid_firmware=HDMI-A-2" /boot/firmware/cmdline.txt \
    || echo "  cmdline.txt: append  drm.edid_firmware=HDMI-A-2:edid/twonk-1080p.bin video=HDMI-A-2:D"

echo "== kernel modules, udev, swap"
# ALSA's default is the USB interface by name: the HDMI ports (the big monitor has audio through
# its EDID) would otherwise take card 0 and the engine would play to the monitor
put etc/asound.conf /etc/asound.conf
put etc/modules /etc/modules            # i2c-dev; modules-load.d/modules.conf links to it
put etc/rpi/swap.conf.d/90-twonk.conf /etc/rpi/swap.conf.d/90-twonk.conf
# lets the i2c group set the ADS1115 range from SETTINGS > CONTROL (the driver's files are root's)
put etc/udev/rules.d/90-twonk-ads1115.rules /etc/udev/rules.d/90-twonk-ads1115.rules
# the 21" monitor's touch controller also shows up as a mouse that breaks multitouch: hidden
put etc/udev/rules.d/90-twonk-touch.rules /etc/udev/rules.d/90-twonk-touch.rules
# the 8.8" DSI strip's backlight, for its LIGHT button (the panel itself: brain/build.sh strip-on)
put etc/udev/rules.d/90-twonk-backlight.rules /etc/udev/rules.d/90-twonk-backlight.rules
# the media drive on USB: mounted again when it drops off the bus and comes back (brain/build.sh install-media)
put etc/udev/rules.d/91-twonk-media.rules /etc/udev/rules.d/91-twonk-media.rules
put etc/systemd/system/twonk-media.service /etc/systemd/system/twonk-media.service
put usr/local/sbin/twonk-media /usr/local/sbin/twonk-media
run chmod 755 /usr/local/sbin/twonk-media
run udevadm control --reload

echo "== the files on the network (SMB): \\\\$(hostname)\\twonk"
put etc/samba/smb.conf /etc/samba/smb.conf
put etc/systemd/system/smbd.service.d/twonk.conf /etc/systemd/system/smbd.service.d/twonk.conf
put srv/twonk/README.txt /srv/twonk/README.txt
put usr/local/sbin/twonk-share /usr/local/sbin/twonk-share
run chmod 755 /usr/local/sbin/twonk-share
run /usr/local/sbin/twonk-share "$USER_NAME"

echo "== services"
put etc/systemd/system/twonk.service /etc/systemd/system/twonk.service
put etc/systemd/system/twonk.service.d/wait-hdmi.conf /etc/systemd/system/twonk.service.d/wait-hdmi.conf
put etc/systemd/system/twonk-blemidi.service /etc/systemd/system/twonk-blemidi.service
put etc/systemd/system/getty@tty1.service.d/autologin.conf /etc/systemd/system/getty@tty1.service.d/autologin.conf
if [ -d "$HERE/opt/twonk-blemidi" ]; then
    run mkdir -p /opt/twonk-blemidi
    run cp -a "$HERE/opt/twonk-blemidi/." /opt/twonk-blemidi/
fi
put etc/systemd/system/bluealsa.service.d/twonk.conf /etc/systemd/system/bluealsa.service.d/twonk.conf   # Bluetooth headphones
run systemctl disable --now bluealsa-aplay.service   # it would play phones through the sound card
run systemctl daemon-reload
run systemctl enable twonk.service twonk-blemidi.service

echo "== the user's session: PipeWire and labwc/kanshi config"
for d in .config/systemd/user .config/labwc .config/kanshi .config/pulse; do
    if [ -e "$HERE/home/atom/$d" ]; then
        run mkdir -p "$HOME_DIR/$d"
        run cp -a "$HERE/home/atom/$d/." "$HOME_DIR/$d/"
    fi
done
run chown -R "$USER_NAME": "$HOME_DIR/.config"

cat <<EOF

== by hand
- userdata/home/atom/.local/share/twonk (next to this script)
  -> $HOME_DIR/.local/share/twonk (sessions, settings)
- the share's password: sudo smbpasswd -a twonk
- SSH host keys, to keep the same host identity: secrets/etc/ssh/ssh_host_* -> /etc/ssh/
- the app: brain/build.sh deploy $USER_NAME@<this host>, then brain/build.sh install-service
- the XIAO MIDI Synthesizer's bridge (ALSA port "XIAO Synth"): limbs/xiaosynth/build.sh bridge-on $USER_NAME@<this host>
- reboot, then check SETTINGS > CONTROL lists the touch panel, 0x30, 0x48 and the ADS1256
EOF
[ $APPLY = 1 ] || echo; [ $APPLY = 1 ] || echo "(dry run - nothing was changed; run with --apply)"
