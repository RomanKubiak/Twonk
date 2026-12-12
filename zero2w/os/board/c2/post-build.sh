#!/bin/sh
# SSH host key and authorized_keys from os/local/ (not in git), as for the Zero; drop the kernel
# modules (everything needed is built in, the root filesystem is in RAM).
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
rm -rf "$TARGET_DIR/lib/modules"
# zeroapp on the C2: HDMI only
sed -i 's|^PIDFILE=.*|&\nexport ZEROAPP_OUTPUT=hdmi|' "$TARGET_DIR/etc/init.d/S90zeroapp"
grep -q 'ZEROAPP_OUTPUT' "$TARGET_DIR/etc/init.d/S90zeroapp" || exit 1
