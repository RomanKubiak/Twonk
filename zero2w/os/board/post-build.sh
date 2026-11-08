#!/bin/sh
# Install the persistent SSH host key and authorized_keys from os/local/ (not in git).
# The root filesystem lives in RAM, so without this the host key would change on every boot.
set -eu

LOCAL="$BR2_EXTERNAL_GROOVECAN_PATH/local"
mkdir -p "$LOCAL"
[ -f "$LOCAL/dropbear_ed25519_host_key" ] || dropbearkey -t ed25519 -f "$LOCAL/dropbear_ed25519_host_key"

rm -rf "$TARGET_DIR/etc/dropbear"
install -D -m 600 "$LOCAL/dropbear_ed25519_host_key" "$TARGET_DIR/etc/dropbear/dropbear_ed25519_host_key"

if [ -f "$LOCAL/authorized_keys" ]; then
    install -D -m 600 "$LOCAL/authorized_keys" "$TARGET_DIR/root/.ssh/authorized_keys"
    chmod 700 "$TARGET_DIR/root/.ssh"
else
    echo "post-build: no $LOCAL/authorized_keys, ssh login will not work" >&2
fi

# WiFi credentials stay out of git: os/local/wpa_supplicant.conf
if [ -f "$LOCAL/wpa_supplicant.conf" ]; then
    install -D -m 600 "$LOCAL/wpa_supplicant.conf" "$TARGET_DIR/etc/wpa_supplicant.conf"
else
    rm -f "$TARGET_DIR/etc/wpa_supplicant.conf"
fi

# the RPi WiFi firmware package covers every Pi; the first-gen Zero W only needs the 43430 files
# (the non-W Zero has no WiFi and simply won't use them)
find "$TARGET_DIR/lib/firmware/brcm" "$TARGET_DIR/lib/firmware/cypress" -type f ! -name 'brcmfmac43430*' \
    -delete 2>/dev/null || true
find "$TARGET_DIR/lib/firmware" -xtype l -delete 2>/dev/null || true

# everything needed is built into the kernel; modules would only fill the RAM root filesystem
rm -rf "$TARGET_DIR/lib/modules"

grep -q '10.55.0.1' "$TARGET_DIR/etc/hosts" || echo '10.55.0.1	groovecan' >> "$TARGET_DIR/etc/hosts"

# Debug login over the USB ACM gadget (ttyGS0 -> /dev/ttyACM* on the 3B), so the Zero is
# reachable even when networking/dropbear is down. Root has no password on this appliance.
grep -q ttyGS0 "$TARGET_DIR/etc/inittab" || \
    echo 'ttyGS0::respawn:/sbin/getty -L 115200 ttyGS0 vt100' >> "$TARGET_DIR/etc/inittab"
