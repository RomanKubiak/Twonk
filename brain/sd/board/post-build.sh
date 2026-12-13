#!/bin/sh
# twonk core: put the instrument's system pieces into the root filesystem. Each comes from
# where it already lives in the repo, so the image and the Raspberry Pi OS setup cannot drift:
#   brain/twonk.service, brain/os/ (the backed-up system: udev, ALSA, EDID),
#   brain/tools/ble-midi/, brain/os/secrets/ (SSH keys, atom's password; private repo, not
#   needed to build). The network is the Ethernet by DHCP only (overlay 10-eth0.network); Wi-Fi
#   is off (dtoverlay=disable-wifi), Bluetooth stays for BLE-MIDI.
set -eu

T=$TARGET_DIR
CORE=$(cd "$BR2_EXTERNAL_TWONK_CORE_PATH/.." && pwd)
REPO=$(cd "$CORE/.." && pwd)
OS=$CORE/os
SECRETS=$OS/secrets
UNITS=$T/etc/systemd/system

enable() {   # enable UNIT for TARGET (a .wants symlink, as systemctl enable would make)
    mkdir -p "$UNITS/$2.wants"
    ln -sf "${3:-/etc/systemd/system}/$1" "$UNITS/$2.wants/$1"
}

# --- the app's service and the system's own --------------------------------------------------
install -D -m 644 "$CORE/twonk.service" "$UNITS/twonk.service"
chmod 755 "$T/usr/local/sbin/twonk-growfs"
install -D -m 644 "$OS/etc/asound.conf" "$T/etc/asound.conf"
for r in "$OS"/etc/udev/rules.d/90-twonk-*.rules; do install -D -m 644 "$r" "$T/etc/udev/rules.d/$(basename "$r")"; done
install -D -m 644 "$OS/edid/twonk-1080p.bin" "$T/lib/firmware/edid/twonk-1080p.bin"

# BLE-MIDI: Bluetooth stays on, and the bridge advertises the core
install -D -m 755 "$CORE/tools/ble-midi/ble_midi_bridge.py" "$T/opt/twonk-blemidi/ble_midi_bridge.py"
install -D -m 644 "$CORE/tools/ble-midi/twonk-blemidi.service" "$UNITS/twonk-blemidi.service"

# --- the user ----------------------------------------------------------------------------------
mkdir -p "$T/home/atom/.local/share/twonk/twonk" "$T/home/atom/.ssh"

# --- secrets: SSH, atom's password --------------------------------------------------------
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
else
    echo "post-build: no $SECRETS - no SSH keys or password in the image (console login as root)" >&2
fi
chmod 700 "$T/home/atom/.ssh"

# --- what starts at boot ------------------------------------------------------------------------
enable twonk.service multi-user.target
enable twonk-blemidi.service multi-user.target
enable twonk-growfs.service local-fs.target
[ -f "$T/usr/lib/systemd/system/bluetooth.service" ] && enable bluetooth.service multi-user.target /usr/lib/systemd/system
[ -f "$T/usr/lib/systemd/system/sshd.service" ] && enable sshd.service multi-user.target /usr/lib/systemd/system

