#!/bin/sh
# One-time setup on the Pi 3B (run with sudo, os.sh setup copies and runs it):
# rpiboot service that boots the Zero from /srv/zero2w/boot, and the 10.55.0.1/24 end of the USB link.
set -eu
cd "$(dirname "$0")"

apt-get install -y rpiboot i2c-tools
grep -qx i2c-dev /etc/modules || echo i2c-dev >> /etc/modules
mkdir -p /srv/zero2w/boot
install -m 755 zero-reset /usr/local/sbin/zero-reset
install -m 644 zero2w-rpiboot.service /etc/systemd/system/
systemctl daemon-reload
systemctl enable --now zero2w-rpiboot.service

# The gadget's host-side MAC is fixed by host_addr in the Zero's S30gadget (configfs ECM)
nmcli connection delete zero2w 2>/dev/null || true
nmcli connection add type ethernet con-name zero2w ifname '*' ethernet.mac-address 02:67:63:00:00:01 \
    ipv4.method manual ipv4.addresses 10.55.0.1/24 ipv6.method disabled connection.autoconnect yes

grep -q 'groovecan-zero' /etc/hosts || printf '10.55.0.2\tgroovecan-zero zero\n' >> /etc/hosts
