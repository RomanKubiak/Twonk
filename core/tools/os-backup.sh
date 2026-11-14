#!/usr/bin/env bash
# Back up everything about the core Pi's OS that is not the stock image, so it can be
# rebuilt on a new SD card or moved to another board (a Pi 4 is next).
#
#   sudo ./os-backup.sh [OUTDIR]          on the Pi; default OUTDIR /tmp/groovecan-os-backup
#
# Writes three trees under OUTDIR:
#   os/        safe to keep in git: boot config, changed and added /etc files, systemd
#              units, user config, /opt and /usr/local scripts, and an inventory of
#              packages, users and every device the instrument uses
#   secrets/   NOT for git: Wi-Fi passwords, SSH host keys and authorised keys,
#              cloud-init user-data, the shadow entries
#   userdata/  NOT for git: groovecan's sessions, autosaves and settings
# and OUTDIR.tar.gz holding all three.
set -uo pipefail

[ "$(id -u)" = 0 ] || { echo "run with sudo" >&2; exit 1; }
OUT=${1:-/tmp/groovecan-os-backup}
USER_NAME=${SUDO_USER:-atom}
HOME_DIR=$(getent passwd "$USER_NAME" | cut -d: -f6)
rm -rf "$OUT"
mkdir -p "$OUT"/{os,secrets,userdata}
OS=$OUT/os
INV=$OS/inventory
mkdir -p "$INV"

# copy SRC (absolute) to TREE, keeping its path and its mode
keep() { local tree=$1 src=$2; [ -e "$src" ] || return 0; mkdir -p "$tree$(dirname "$src")"; cp -a "$src" "$tree$src"; }

# what is a secret: anything matching goes to secrets/ instead of os/
is_secret() {
    case "$1" in
        /etc/NetworkManager/system-connections/*|/etc/wpa_supplicant/*.conf) return 0 ;;
        /etc/ssh/ssh_host_*|/etc/shadow*|/etc/gshadow*|/etc/machine-id|/etc/security/opasswd) return 0 ;;
        /boot/firmware/user-data|/boot/firmware/network-config) return 0 ;;
        /etc/wayvnc/*.pem|/etc/ssl/private/*|/etc/ppp/*-secrets) return 0 ;;
        */.ssh/*|*/tigervnc/passwd) return 0 ;;
        *) return 1 ;;
    esac
}
save() {
    if [ -d "$1" ]; then   # a directory: each file on its own, so the secrets in it are caught
        # logs and pid files are runtime clutter; a ':' in a name cannot be checked out on Windows
        find "$1" -xdev -type f ! -name '*.log' ! -name '*.pid' ! -name '*:*' | while read -r f; do save "$f"; done
        return
    fi
    if is_secret "$1"; then keep "$OUT/secrets" "$1"; else keep "$OS" "$1"; fi
}

echo "== boot"
for f in config.txt cmdline.txt user-data network-config meta-data issue.txt; do save "/boot/firmware/$f"; done

echo "== /etc: package config files changed from what the package shipped"
dpkg-query -W -f='${Conffiles}\n' '*' 2>/dev/null \
    | awk 'NF>=2 && $3!="obsolete" {print $2"  "$1}' \
    | md5sum -c 2>/dev/null | sed -n 's/: FAILED$//p' | sort -u > "$INV/etc-changed.txt"
while read -r f; do save "$f"; done < "$INV/etc-changed.txt"

echo "== /etc: files no package owns (added by hand or by setup)"
# generated caches and per-boot state are left out; everything else is somebody's choice
cat /var/lib/dpkg/info/*.list 2>/dev/null | sort -u > /tmp/.owned.$$
find /etc -xdev \( -type f -o -type l \) | sort > /tmp/.all.$$
comm -23 /tmp/.all.$$ /tmp/.owned.$$ \
    | grep -v -E '^/etc/(ld\.so\.cache|\.pwd\.lock|ssl/certs/|alternatives/|rc[0-6S]\.d/|fonts/|dconf/db/|apparmor\.d/cache/|udev/hwdb\.bin|.*-$|.*\.dpkg-(old|dist|new)$)' \
    | grep -v -E '\.wants/|\.requires/' > "$INV/etc-added.txt"
rm -f /tmp/.owned.$$ /tmp/.all.$$
while read -r f; do [ -f "$f" ] && save "$f"; done < "$INV/etc-added.txt"

echo "== systemd: units and drop-ins, and what is enabled"
find /etc/systemd/system -xdev -type f | while read -r f; do save "$f"; done
systemctl list-unit-files --state=enabled --no-legend --no-pager | awk '{print $1}' > "$INV/units-enabled.txt"
systemctl list-unit-files --state=disabled --no-legend --no-pager | awk '{print $1}' \
    | grep -E 'groovecan|zero2w|destructor|catframes|motion|ustreamer|vnc' > "$INV/units-custom-disabled.txt" || true
sudo -u "$USER_NAME" XDG_RUNTIME_DIR=/run/user/$(id -u "$USER_NAME") \
    systemctl --user list-unit-files --state=enabled --no-legend --no-pager 2>/dev/null | awk '{print $1}' > "$INV/user-units-enabled.txt"

echo "== user config, /opt, /usr/local"
for d in .config/systemd .config/labwc .config/kanshi .config/pulse .config/pipewire .config/wireplumber \
         .config/tigervnc .config/procps .config/user-dirs.dirs .config/user-dirs.locale .config/mimeapps.list \
         .bashrc .profile; do
    save "$HOME_DIR/$d"
done
for f in "$HOME_DIR"/.ssh/authorized_keys "$HOME_DIR"/.ssh/config; do keep "$OUT/secrets" "$f"; done
keep "$OS" /opt/groovecan-blemidi
keep "$OS" /usr/local/sbin
# scripts go into git; the compiled tools beside them are rebuilt, not kept
mkdir -p "$OS/usr/local/bin"
find /usr/local/bin -maxdepth 1 -type f -size -64k -exec cp -a {} "$OS/usr/local/bin/" \;
find /usr/local/bin -maxdepth 1 -type f -size +64k -printf '%f %s bytes\n' > "$INV/usr-local-bin-binaries.txt"
keep "$OUT/userdata" /usr/local/bin
keep "$OS" /usr/local/share/destructor_playlist.txt
crontab -u "$USER_NAME" -l > "$INV/crontab-$USER_NAME.txt" 2>/dev/null || true
crontab -l > "$INV/crontab-root.txt" 2>/dev/null || true
ls -la /srv/zero2w/boot > "$INV/srv-zero2w-boot.txt" 2>/dev/null || true

echo "== groovecan's own data"
keep "$OUT/userdata" "$HOME_DIR/.local/share/groovecan"
ls -la "$HOME_DIR/groovecan" > "$INV/groovecan-app-dir.txt" 2>/dev/null
du -sh "$HOME_DIR"/groovecan/packs >> "$INV/groovecan-app-dir.txt" 2>/dev/null

echo "== secrets: the shadow lines of the users that matter"
getent shadow root "$USER_NAME" > "$OUT/secrets/shadow-entries.txt" 2>/dev/null || true

echo "== inventory: system"
{
    cat /proc/device-tree/model; echo
    grep PRETTY_NAME /etc/os-release
    uname -a
    echo "boot partitions:"; lsblk -o NAME,SIZE,FSTYPE,PARTUUID,MOUNTPOINT
} > "$INV/system.txt"
apt-mark showmanual | sort > "$INV/packages-manual.txt"
dpkg --get-selections > "$INV/packages-all.txt"
cp -a /etc/apt/sources.list.d "$OS/etc/apt-sources.list.d" 2>/dev/null || true
pip3 list --user 2>/dev/null > "$INV/pip-user.txt" || true
{
    id "$USER_NAME"
    for g in $(id -nG "$USER_NAME"); do getent group "$g"; done
} > "$INV/user-groups.txt"
grep -E "^($USER_NAME|root):" /etc/passwd > "$INV/passwd-entries.txt"

echo "== inventory: devices"
{
    echo "### lsusb"; lsusb
    echo; echo "### lsusb -t"; lsusb -t
    echo; echo "### /dev/serial/by-id"; ls -l /dev/serial/by-id 2>/dev/null
    echo; echo "### /dev/v4l/by-id"; ls -l /dev/v4l/by-id 2>/dev/null
} > "$INV/usb.txt"
{
    echo "### cards"; cat /proc/asound/cards
    echo; echo "### aplay -l"; aplay -l 2>&1
    echo; echo "### arecord -l"; arecord -l 2>&1
    echo; echo "### amidi -l"; amidi -l 2>&1
    echo; echo "### aconnect -l"; aconnect -l 2>&1
} > "$INV/audio-midi.txt"
{
    echo "### i2c buses"; ls -l /dev/i2c-* 2>/dev/null
    for b in 1 2; do echo; echo "### i2cdetect -y $b"; /usr/sbin/i2cdetect -y "$b" 2>&1; done
    echo; echo "### bound i2c devices"; ls -l /sys/bus/i2c/devices/
    echo; echo "### iio"; for d in /sys/bus/iio/devices/iio:device*; do echo "$d $(cat "$d/name") -> $(readlink -f "$d")"; done
    echo; echo "### spi"; ls -l /dev/spidev* 2>/dev/null; ls /sys/bus/spi/devices/
    echo; echo "### gpio in use"; cat /sys/kernel/debug/gpio 2>/dev/null || gpioinfo 2>/dev/null | grep -v unused
    echo; echo "### pins the hardware uses (AD/DA hat, I2C, SPI)"
    pinctrl get 2,3,8,9,10,11,17,18,22,23 2>/dev/null
} > "$INV/i2c-spi-gpio.txt"
{
    echo "### input devices"; cat /proc/bus/input/devices
    echo; echo "### /dev/input/by-id"; ls -l /dev/input/by-id 2>/dev/null
    echo; echo "### /dev/input/by-path"; ls -l /dev/input/by-path 2>/dev/null
    echo; echo "### display"; for c in /sys/class/drm/card*-*; do echo "$c: $(cat "$c/status" 2>/dev/null) $(cat "$c/modes" 2>/dev/null | head -1)"; done
} > "$INV/input-display.txt"
{
    echo "### addresses"; ip -br addr
    echo; echo "### routes"; ip route
    echo; echo "### NetworkManager connections (no secrets)"
    nmcli -f NAME,UUID,TYPE,DEVICE,AUTOCONNECT connection show 2>/dev/null
    for c in $(nmcli -g NAME connection show 2>/dev/null | tr ' ' '?'); do
        c=${c//\?/ }
        echo; echo "## $c"
        nmcli -f connection.interface-name,ipv4.method,ipv4.addresses,ipv4.gateway,ipv6.method,802-11-wireless.ssid connection show "$c" 2>/dev/null
    done
} > "$INV/network.txt"
{
    echo "### loaded modules"; lsmod
    echo; echo "### device tree overlays applied at runtime"; dtoverlay -l 2>&1
    echo; echo "### firmware config as the firmware read it"; vcgencmd get_config int 2>&1; vcgencmd get_config str 2>&1
} > "$INV/kernel-firmware.txt"

chown -R "$USER_NAME": "$OUT"
# Removed first: in /tmp the kernel's protected_regular stops even root writing into a file
# another user owns, so a second run's tar failed and left the first run's archive behind.
rm -f "$OUT.tar.gz"
tar -C "$(dirname "$OUT")" -czf "$OUT.tar.gz" "$(basename "$OUT")" || { echo "tar failed" >&2; exit 1; }
chown "$USER_NAME": "$OUT.tar.gz"
echo "== done: $OUT  ($(du -sh "$OUT.tar.gz" | cut -f1) archive at $OUT.tar.gz)"
