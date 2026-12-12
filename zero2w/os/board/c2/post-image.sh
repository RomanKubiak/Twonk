#!/bin/sh
# Sign U-Boot for the S905 (Hardkernel's bl* blobs), make the card image, and collect what the
# core serves over TFTP into images/c2net/ (os.sh deploy copies it to the core's /srv/tftp/c2).
set -eu
BOARD_DIR="$(dirname "$0")"

"$HOST_DIR"/bin/fip_create --bl30 "$BINARIES_DIR"/bl30.bin --bl301 "$BINARIES_DIR"/bl301.bin \
    --bl31 "$BINARIES_DIR"/bl31.bin --bl33 "$BINARIES_DIR"/u-boot.bin "$BINARIES_DIR"/fip.bin
cat "$BINARIES_DIR"/bl2.package "$BINARIES_DIR"/fip.bin > "$BINARIES_DIR"/boot_new.bin
"$HOST_DIR"/bin/amlbootsig "$BINARIES_DIR"/boot_new.bin "$BINARIES_DIR"/u-boot.img
dd if="$BINARIES_DIR"/u-boot.img of="$BINARIES_DIR"/uboot-odc2.img bs=512 skip=96 2>/dev/null

cp "$BOARD_DIR"/groovecan.txt "$BINARIES_DIR"/
support/scripts/genimage.sh -c "$BOARD_DIR"/genimage.cfg

NET="$BINARIES_DIR"/c2net
rm -rf "$NET"; mkdir -p "$NET"
cp "$BINARIES_DIR"/Image "$BINARIES_DIR"/meson-gxbb-odroidc2.dtb "$BINARIES_DIR"/rootfs.cpio.gz \
   "$BINARIES_DIR"/boot.scr "$NET"/
ls -l "$NET" "$BINARIES_DIR"/groovecan-c2.img
