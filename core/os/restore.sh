#!/usr/bin/env bash
# Put the groovecan parts of the core's OS back on a fresh Raspberry Pi OS (trixie, arm64).
#
#   sudo ./restore.sh            dry run: print what would change
#   sudo ./restore.sh --apply    do it
#
# Only what the instrument needs is restored. The disabled leftovers of the camera project
# (motion, catframes, destructor, the timelapse cron job) are left out on purpose; take
# them from etc/ and inventory/ by hand if wanted. Secrets (Wi-Fi, SSH keys) and the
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
# the subset of inventory/packages-manual.txt groovecan uses; the full list is there
PKGS="i2c-tools gpiod python3-libgpiod python3-spidev python3-smbus2 python3-rtmidi python3-dbus
      bluez pi-bluetooth rpiboot picotool teensy-loader-cli uhubctl rsync sox libasound2-dev
      libsdl2-2.0-0 libegl1 libegl-mesa0 libgbm1 libgles2 libgl1-mesa-dri mesa-libgallium systemd-coredump"
# (a Lite image has no Mesa: SDL then fails with "EGL not initialized" - it loads EGL at run time,
#  so ldd on the app does not show it)
run apt-get update
run apt-get install -y $PKGS

echo "== Wi-Fi country (a fresh image keeps Wi-Fi and Bluetooth rfkill-blocked until it is set;
#    the BLE-MIDI bridge fails with org.bluez.Error.Failed while blocked)"
run raspi-config nonint do_wifi_country PL

echo "== avahi off, as it was"
run systemctl disable --now avahi-daemon.service avahi-daemon.socket

echo "== the Zero's boot files go here (zero2w/os/os.sh deploy fills it)"
run mkdir -p /srv/zero2w/boot

echo "== groups"
for g in i2c spi gpio audio video input render plugdev dialout; do
    getent group "$g" >/dev/null && run usermod -aG "$g" "$USER_NAME"
done

echo "== boot config (the [all] lines of the backup; merge any board-specific lines by hand)"
CFG=/boot/firmware/config.txt
for line in "dtparam=i2c_arm=on,i2c_baudrate=400000" "dtparam=spi=on" "dtparam=audio=off" \
            "dtoverlay=ads1115,addr=0x48" "disable_splash=1" "boot_delay=0"; do
    grep -qxF "$line" "$CFG" || { echo "+ add to $CFG: $line"; [ $APPLY = 1 ] && echo "$line" >> "$CFG"; }
done
grep -q "^dtoverlay=dwc2,dr_mode=peripheral" "$CFG"     || echo "  config.txt: add  [pi4] / dtoverlay=dwc2,dr_mode=peripheral / [all]  (USB-C as the gadget)"
grep -q "video=HDMI-A-1:800x480M@60" /boot/firmware/cmdline.txt \
    || echo "  cmdline.txt: append  video=HDMI-A-1:800x480M@60  (keep this card's own root=PARTUUID)"
# the 21" monitor on HDMI1 sends no EDID and no hotplug: KMS calls the port disconnected. A forced
# video=HDMI-A-2:1920x1080@60D gets GTF timings ("signal out of range"); an EDID with the CEA
# 1080p60 timing and an HDMI block (edid/make_edid.py) gives the standard mode and the right range.
run install -D -m 644 "$HERE/edid/groovecan-1080p.bin" /lib/firmware/edid/groovecan-1080p.bin
grep -q "drm.edid_firmware=HDMI-A-2" /boot/firmware/cmdline.txt \
    || echo "  cmdline.txt: append  drm.edid_firmware=HDMI-A-2:edid/groovecan-1080p.bin video=HDMI-A-2:D"

echo "== kernel modules, udev, swap"
# ALSA's default is the USB interface by name: the HDMI ports (the big monitor has audio through
# its EDID) would otherwise take card 0 and the engine would play to the monitor
put etc/asound.conf /etc/asound.conf
put etc/modules /etc/modules            # i2c-dev; modules-load.d/modules.conf links to it
put etc/rpi/swap.conf.d/90-groovecan.conf /etc/rpi/swap.conf.d/90-groovecan.conf
# lets the i2c group set the ADS1115 range from SETTINGS > CONTROL (the driver's files are root's)
put etc/udev/rules.d/90-groovecan-ads1115.rules /etc/udev/rules.d/90-groovecan-ads1115.rules
# the 21" monitor's touch controller also shows up as a mouse that breaks multitouch: hidden
put etc/udev/rules.d/90-groovecan-touch.rules /etc/udev/rules.d/90-groovecan-touch.rules
run udevadm control --reload

echo "== services"
put etc/systemd/system/groovecan.service /etc/systemd/system/groovecan.service
put etc/systemd/system/groovecan-blemidi.service /etc/systemd/system/groovecan-blemidi.service
put etc/systemd/system/zero2w-rpiboot.service /etc/systemd/system/zero2w-rpiboot.service
put etc/systemd/system/getty@tty1.service.d/autologin.conf /etc/systemd/system/getty@tty1.service.d/autologin.conf
if [ -d "$HERE/opt/groovecan-blemidi" ]; then
    run mkdir -p /opt/groovecan-blemidi
    run cp -a "$HERE/opt/groovecan-blemidi/." /opt/groovecan-blemidi/
fi
put usr/local/sbin/zero-reset /usr/local/sbin/zero-reset
# the USB-C port as an audio + MIDI device, for the effects host (Pi 4 and later only)
put etc/systemd/system/groovecan-gadget.service /etc/systemd/system/groovecan-gadget.service
put usr/local/sbin/groovecan-gadget /usr/local/sbin/groovecan-gadget
put etc/default/groovecan-gadget /etc/default/groovecan-gadget
run systemctl daemon-reload
run systemctl enable groovecan.service groovecan-blemidi.service zero2w-rpiboot.service groovecan-gadget.service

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
- secrets/etc/NetworkManager/system-connections/*.nmconnection (next to this script)
  -> /etc/NetworkManager/system-connections/
  (mode 600, then: nmcli connection reload) - zero2w is the USB link to the visualizer
- userdata/home/atom/.local/share/groovecan (next to this script)
  -> $HOME_DIR/.local/share/groovecan (sessions, settings)
- SSH host keys, to keep the same host identity: secrets/etc/ssh/ssh_host_* -> /etc/ssh/
- /srv/zero2w/boot: build it from zero2w/ in the repo
- the app: core/build.sh deploy $USER_NAME@<this host>, then core/build.sh install-service
- the XIAO MIDI Synthesizer's bridge (ALSA port "XIAO Synth"): xiaosynth/build.sh bridge-on $USER_NAME@<this host>
- reboot, then check SETTINGS > CONTROL lists the touch panel, 0x30, 0x48 and the ADS1256
EOF
[ $APPLY = 1 ] || echo; [ $APPLY = 1 ] || echo "(dry run - nothing was changed; run with --apply)"
