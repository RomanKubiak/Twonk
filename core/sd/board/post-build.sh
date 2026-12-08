#!/bin/sh
# groovecan core: put the instrument's system pieces into the root filesystem. Each comes from
# where it already lives in the repo, so the image and the Raspberry Pi OS setup cannot drift:
#   core/groovecan.service, core/os/ (the backed-up system: gadget, udev, ALSA, EDID),
#   core/tools/ble-midi/, zero2w/ (the Zero's rpiboot files, when they have been built),
#   core/os/secrets/ (SSH keys, Wi-Fi, atom's password; private repo, not needed to build).
set -eu

T=$TARGET_DIR
CORE=$(cd "$BR2_EXTERNAL_GROOVECAN_CORE_PATH/.." && pwd)
REPO=$(cd "$CORE/.." && pwd)
OS=$CORE/os
SECRETS=$OS/secrets
UNITS=$T/etc/systemd/system

enable() {   # enable UNIT for TARGET (a .wants symlink, as systemctl enable would make)
    mkdir -p "$UNITS/$2.wants"
    ln -sf "${3:-/etc/systemd/system}/$1" "$UNITS/$2.wants/$1"
}

# --- the app's service and the system's own --------------------------------------------------
install -D -m 644 "$CORE/groovecan.service" "$UNITS/groovecan.service"
install -D -m 644 "$OS/etc/systemd/system/groovecan-gadget.service" "$UNITS/groovecan-gadget.service"
install -D -m 755 "$OS/usr/local/sbin/groovecan-gadget" "$T/usr/local/sbin/groovecan-gadget"
install -D -m 644 "$OS/etc/default/groovecan-gadget" "$T/etc/default/groovecan-gadget"
install -D -m 755 "$OS/usr/local/sbin/zero-reset" "$T/usr/local/sbin/zero-reset"
chmod 755 "$T/usr/local/sbin/groovecan-growfs"
install -D -m 644 "$OS/etc/asound.conf" "$T/etc/asound.conf"
for r in "$OS"/etc/udev/rules.d/90-groovecan-*.rules; do install -D -m 644 "$r" "$T/etc/udev/rules.d/$(basename "$r")"; done
install -D -m 644 "$OS/edid/groovecan-1080p.bin" "$T/lib/firmware/edid/groovecan-1080p.bin"

# BLE-MIDI: Bluetooth stays on, and the bridge advertises the core
install -D -m 755 "$CORE/tools/ble-midi/ble_midi_bridge.py" "$T/opt/groovecan-blemidi/ble_midi_bridge.py"
install -D -m 644 "$CORE/tools/ble-midi/groovecan-blemidi.service" "$UNITS/groovecan-blemidi.service"

# the visualizer Zero boots over USB from here: its files, when the Zero's image has been built
install -D -m 644 "$OS/etc/systemd/system/zero2w-rpiboot.service" "$UNITS/zero2w-rpiboot.service"
mkdir -p "$UNITS/zero2w-rpiboot.service.d"
printf '[Unit]\n# nothing to serve without the Zero'"'"'s files (zero2w/os/os.sh deploy puts them here)\nConditionPathExists=/srv/zero2w/boot/config.txt\n' \
    > "$UNITS/zero2w-rpiboot.service.d/files.conf"
ZERO_BOOT=$REPO/zero2w/build/os/images/rpiboot
rm -rf "$T/srv/zero2w/boot"
if [ -f "$ZERO_BOOT/config.txt" ]; then
    mkdir -p "$T/srv/zero2w/boot"
    cp -r "$ZERO_BOOT"/. "$T/srv/zero2w/boot/"
else
    echo "post-build: no $ZERO_BOOT - the Zero's files are not in the image" >&2
fi

# --- the user ----------------------------------------------------------------------------------
mkdir -p "$T/home/atom/.local/share/groovecan/groovecan" "$T/home/atom/.ssh"

# --- secrets: SSH, Wi-Fi, atom's password --------------------------------------------------------
if [ -d "$SECRETS" ]; then
    for k in "$SECRETS"/etc/ssh/ssh_host_*_key; do
        [ -f "$k" ] || continue
        install -D -m 600 "$k" "$T/etc/ssh/$(basename "$k")"
        install -D -m 644 "$k.pub" "$T/etc/ssh/$(basename "$k").pub"
    done
    if [ -f "$SECRETS/home/atom/.ssh/authorized_keys" ]; then
        install -m 600 "$SECRETS/home/atom/.ssh/authorized_keys" "$T/home/atom/.ssh/authorized_keys"
        install -D -m 600 "$SECRETS/home/atom/.ssh/authorized_keys" "$T/root/.ssh/authorized_keys"
        chmod 700 "$T/root/.ssh"
    fi
    # atom's password, as the old system had it
    hash=$(awk -F: '$1=="atom" {print $2}' "$SECRETS/etc/shadow" 2>/dev/null || true)
    if [ -n "$hash" ]; then
        awk -F: -v OFS=: -v h="$hash" '$1=="atom" {$2=h} {print}' "$T/etc/shadow" > "$T/etc/shadow.new"
        mv "$T/etc/shadow.new" "$T/etc/shadow"
        chmod 600 "$T/etc/shadow"
    fi
    # the Wi-Fi networks NetworkManager knew, for wpa_supplicant
    conf=$T/etc/wpa_supplicant/wpa_supplicant-wlan0.conf
    mkdir -p "$(dirname "$conf")"
    printf 'ctrl_interface=/run/wpa_supplicant\nupdate_config=1\ncountry=PL\n' > "$conf"
    for c in "$SECRETS"/etc/NetworkManager/system-connections/*.nmconnection; do
        [ -f "$c" ] || continue
        ssid=$(sed -n 's/^ssid=//p' "$c" | head -1)
        psk=$(sed -n 's/^psk=//p' "$c" | head -1)
        [ -n "$ssid" ] && [ -n "$psk" ] || continue
        printf '\nnetwork={\n\tssid="%s"\n\tpsk="%s"\n}\n' "$ssid" "$psk" >> "$conf"
    done
    chmod 600 "$conf"
    grep -q 'network={' "$conf" && enable wpa_supplicant@wlan0.service multi-user.target /usr/lib/systemd/system
else
    echo "post-build: no $SECRETS - no SSH keys, Wi-Fi or password in the image (console login as root)" >&2
fi
chmod 700 "$T/home/atom/.ssh"

# --- what starts at boot ------------------------------------------------------------------------
enable groovecan.service multi-user.target
enable groovecan-gadget.service multi-user.target
enable groovecan-blemidi.service multi-user.target
enable zero2w-rpiboot.service sysinit.target
enable groovecan-growfs.service local-fs.target
[ -f "$T/usr/lib/systemd/system/bluetooth.service" ] && enable bluetooth.service multi-user.target /usr/lib/systemd/system
[ -f "$T/usr/lib/systemd/system/sshd.service" ] && enable sshd.service multi-user.target /usr/lib/systemd/system

grep -q '10.55.0.2' "$T/etc/hosts" || printf '10.55.0.2\tzero\n' >> "$T/etc/hosts"
