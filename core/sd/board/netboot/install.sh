#!/bin/bash
# Lay the build out for network boot on this server (run as root; sd.sh netboot does):
#   $NETROOT/tftp/     the boot files the Pi 4 fetches over TFTP (cmdline.txt points at the NFS root)
#   $NETROOT/rootfs/   the root filesystem, exported over NFS
# What the core keeps (its sessions and settings, the first-boot marker, the journal) survives an
# update: the new root is synced over the old one around those. Nothing else on the server is
# touched: the DHCP, TFTP and NFS settings are in this directory (README.md, "Network boot").
#
#   install.sh IMAGES_DIR        (core/sd/images, from sd.sh)
#   SERIAL=1a2b3c4d install.sh   also answer under the Pi's serial-number directory
set -euo pipefail

IMAGES=${1:?usage: $0 IMAGES_DIR}
NETROOT=${NETROOT:-/srv/groovecan-core}
[ "$(id -u)" = 0 ] || { echo "run as root (the root filesystem has root-owned files)" >&2; exit 1; }
[ -d "$IMAGES/netboot" ] && [ -f "$IMAGES/rootfs.tar" ] || { echo "no netboot/ or rootfs.tar in $IMAGES - build first" >&2; exit 1; }

mkdir -p "$NETROOT/tftp" "$NETROOT/rootfs"
rsync -rt --delete "$IMAGES/netboot/" "$NETROOT/tftp/"
# the bootloader asks for <serial>/start4.elf first (TFTP_PREFIX=0, the default)
[ -n "${SERIAL:-}" ] && ln -sfn . "$NETROOT/tftp/$SERIAL"

NEW=$NETROOT/rootfs.new
rm -rf "$NEW"
mkdir -p "$NEW"
tar -C "$NEW" --numeric-owner -xpf "$IMAGES/rootfs.tar"
rsync -aHAX --numeric-ids --delete \
    --exclude=/home/atom/.local/share/groovecan/ --exclude=/var/lib/groovecan/ \
    --exclude=/var/log/journal/ --exclude=/etc/machine-id \
    "$NEW/" "$NETROOT/rootfs/"
rm -rf "$NEW"
echo "netboot: $NETROOT/tftp ($(ls "$NETROOT/tftp" | wc -l) files), $NETROOT/rootfs ($(du -sh "$NETROOT/rootfs" | cut -f1))"
echo "cmdline: $(cat "$NETROOT/tftp/cmdline.txt")"
