#!/bin/sh
# Make the card image (Armbian's U-Boot in front), and collect what the
# core serves over TFTP into images/c2net/ (os.sh deploy copies it to the core's /srv/tftp/c2).
set -eu
BOARD_DIR="$(dirname "$0")"

cp "$BOARD_DIR"/u-boot-armbian.bin "$BINARIES_DIR"/
cp "$BOARD_DIR"/groovecan.txt "$BINARIES_DIR"/
support/scripts/genimage.sh -c "$BOARD_DIR"/genimage.cfg

NET="$BINARIES_DIR"/c2net
rm -rf "$NET"; mkdir -p "$NET"
cp "$BINARIES_DIR"/Image "$BINARIES_DIR"/meson-gxbb-odroidc2.dtb "$BINARIES_DIR"/rootfs.cpio.gz \
   "$BINARIES_DIR"/boot.scr "$NET"/
ls -l "$NET" "$BINARIES_DIR"/groovecan-c2.img
