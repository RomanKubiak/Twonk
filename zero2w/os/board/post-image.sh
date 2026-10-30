#!/bin/sh
# Collect what rpiboot serves to the Zero into images/rpiboot/ (copied to the 3B by os.sh deploy).
set -eu

OUT="$BINARIES_DIR/rpiboot"
FW="$BINARIES_DIR/rpi-firmware"
rm -rf "$OUT"
mkdir -p "$OUT/overlays"
cp "$FW/bootcode.bin" "$FW/start.elf" "$FW/fixup.dat" "$FW/config.txt" "$FW/cmdline.txt" "$OUT/"
cp "$FW/overlays/dwc2.dtbo" "$FW/overlays/vc4-kms-v3d.dtbo" "$FW/overlays/disable-bt.dtbo" "$OUT/overlays/"
"$BUILD_DIR"/linux-custom/scripts/dtc/dtc -@ -q -I dts -O dtb \
    -o "$OUT/overlays/groovecan.dtbo" "$BR2_EXTERNAL_GROOVECAN_PATH/board/groovecan-overlay.dts"
cp "$BINARIES_DIR/zImage" "$BINARIES_DIR/rootfs.cpio.gz" "$OUT/"
# both first-gen dtbs; the firmware picks the one matching the board (Zero vs Zero W)
cp "$BINARIES_DIR/bcm2835-rpi-zero-w.dtb" "$BINARIES_DIR/bcm2835-rpi-zero.dtb" "$OUT/"
ls -l "$OUT"
