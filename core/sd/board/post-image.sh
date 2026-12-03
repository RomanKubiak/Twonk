#!/bin/bash
# groovecan core: the SD card image, and the same boot files laid out for network boot.
#   images/sdcard.img       boot (FAT, GCBOOT) + root (ext4, grown to fill the card on first boot)
#   images/netboot/         what TFTP serves: the boot partition's files with cmdline-nfs.txt as
#                           cmdline.txt (NETBOOT_SERVER / NETBOOT_ROOT fill it in)
#   images/rootfs.tar       the root filesystem for the NFS export (sd.sh netboot unpacks it)
set -euo pipefail

BOARD=$BR2_EXTERNAL_GROOVECAN_CORE_PATH/board
NETBOOT_SERVER=${NETBOOT_SERVER:-192.168.41.1}
NETBOOT_ROOT=${NETBOOT_ROOT:-/srv/groovecan-core/rootfs}

# the overlays built with this kernel (external.mk), over the firmware package's
OVL=$(ls -d "$BUILD_DIR"/linux-custom/arch/arm64/boot/dts/overlays)
ls "$OVL"/*.dtbo >/dev/null
mkdir -p "$BINARIES_DIR/rpi-firmware/overlays"
cp "$OVL"/*.dtbo "$BINARIES_DIR/rpi-firmware/overlays/"
[ -f "$OVL/overlay_map.dtb" ] && cp "$OVL/overlay_map.dtb" "$BINARIES_DIR/rpi-firmware/overlays/"

# the boot files: the firmware (start4.elf, overlays, config.txt, cmdline.txt), the dtb, the kernel
FILES=()
for f in "$BINARIES_DIR"/*.dtb "$BINARIES_DIR"/rpi-firmware/*; do FILES+=("${f#$BINARIES_DIR/}"); done
FILES+=("Image")
BOOT_FILES=$(printf '\t\t\t"%s",\n' "${FILES[@]}")
# (awk, not sed: the list is several lines)
awk -v files="$BOOT_FILES" '{ if ($0 ~ /#BOOT_FILES#/) print files; else print }'     "$BOARD/genimage.cfg.in" > "$BINARIES_DIR/genimage.cfg"

ROOTPATH_TMP=$(mktemp -d)
trap 'rm -rf "$ROOTPATH_TMP"' EXIT
rm -rf "$BUILD_DIR/genimage.tmp"
genimage --rootpath "$ROOTPATH_TMP" --tmppath "$BUILD_DIR/genimage.tmp" \
    --inputpath "$BINARIES_DIR" --outputpath "$BINARIES_DIR" --config "$BINARIES_DIR/genimage.cfg"

# network boot: the same files, flat, as the Pi 4's bootloader fetches them over TFTP
NB=$BINARIES_DIR/netboot
rm -rf "$NB"
mkdir -p "$NB"
cp -r "$BINARIES_DIR"/rpi-firmware/. "$NB/"
cp "$BINARIES_DIR"/*.dtb "$BINARIES_DIR/Image" "$NB/"
sed -e "s|@NETBOOT_SERVER@|$NETBOOT_SERVER|g" -e "s|@NETBOOT_ROOT@|$NETBOOT_ROOT|g" \
    "$BOARD/netboot/cmdline-nfs.txt" > "$NB/cmdline.txt"
echo "post-image: sdcard.img, netboot/ (root on $NETBOOT_SERVER:$NETBOOT_ROOT), rootfs.tar"
