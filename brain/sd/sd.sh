#!/usr/bin/env bash
# The core's own operating system: a Buildroot image for the Raspberry Pi 4 with twonk on it.
# It boots from an SD card or a USB SSD: the same image serves both (see ../../scripture/brain/sd.md).
#
#   ./sd.sh                  build -> images/twonk-core-sdcard.img(.xz)
#   ./sd.sh menuconfig       any Buildroot target: menuconfig, linux-menuconfig, twonk-rebuild ...
#   ./sd.sh savedefconfig    write the config back to configs/twonk_core_rpi4_defconfig
#   ./sd.sh flash /dev/sdX   write the image to a card in this machine (asks first)
#   ./sd.sh shell            shell in the build container
#   ./sd.sh image            (re)build the container image only
#
# The build tree is big (10-15 GB), so it lives outside the repo: OUT, by default
# /data/devel/twonk-br/core-sd. Downloads are shared with the Zero's build (eyes/c2/build/dl),
# and so is the Buildroot checkout (the eyes/c2/buildroot submodule).
set -euo pipefail

cd "$(dirname "$0")"
SD=$PWD
REPO=$(cd ../.. && pwd)
IMAGE=twonk-core-sd:latest
OUT=${OUT:-/data/devel/twonk-br/core-sd}
DL=${DL:-$REPO/eyes/c2/build/dl}
DEFCONFIG=twonk_core_rpi4_defconfig

image() { podman build -t "$IMAGE" -f Containerfile .; }
ensure_image() { podman image exists "$IMAGE" || image; }
run() {
    local tty=; [ -t 0 ] && tty=-it
    mkdir -p "$OUT" "$DL"
    # the repo as /src (the app's sources and its siblings: odyssey, evolver, resources ...), the
    # build tree as /out, the shared downloads as /dl
    podman run --rm $tty --userns=keep-id -v "$REPO":/src:Z -v "$OUT":/out:Z -v "$DL":/dl:Z \
        -w /src -e BR2_DL_DIR=/dl "$IMAGE" "$@"
}
br() { ensure_image; run make -C /src/eyes/c2/buildroot O=/out BR2_EXTERNAL=/src/brain/sd "$@"; }

collect() {
    # what is worth keeping from the build, next to this script (images/ is not in git)
    rm -rf images
    mkdir -p images
    cp "$OUT/images/sdcard.img" images/twonk-core-sdcard.img
    # compressed, for Raspberry Pi Imager / balenaEtcher (they take .img.xz as it is)
    xz -T0 -6 -k -f images/twonk-core-sdcard.img
    (cd images && sha256sum twonk-core-sdcard.img twonk-core-sdcard.img.xz > SHA256SUMS)
    ls -lh images
}

case "${1:-build}" in
    image) image ;;
    shell) ensure_image; run bash ;;
    build)
        [ -f "$REPO/eyes/c2/buildroot/Makefile" ] || git -C "$REPO" submodule update --init eyes/c2/buildroot
        [ "$OUT/.config" -nt "configs/$DEFCONFIG" ] || br $DEFCONFIG
        # the app is built from the working tree: Buildroot cannot see edits there by itself
        [ -d "$OUT/build/twonk-local" ] && br twonk-rebuild
        br
        collect
        ;;
    savedefconfig) br savedefconfig BR2_DEFCONFIG=/src/brain/sd/configs/$DEFCONFIG ;;
    flash)
        dev=${2:?usage: $0 flash /dev/sdX}
        [ -b "$dev" ] || { echo "$dev is not a block device" >&2; exit 1; }
        lsblk -o NAME,SIZE,MODEL,MOUNTPOINT "$dev"
        read -r -p "Write images/twonk-core-sdcard.img to $dev, erasing it? [y/N] " ok
        [ "$ok" = y ] || exit 1
        sudo dd if=images/twonk-core-sdcard.img of="$dev" bs=4M conv=fsync status=progress
        ;;
    *) br "$@" ;;
esac
