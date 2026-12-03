#!/usr/bin/env bash
# The core's own operating system: a Buildroot image for the Raspberry Pi 4 with groovecan on it.
# It boots from an SD card (or a USB SSD), or over the network: the same build serves both
# (see README.md).
#
#   ./sd.sh                  build -> images/groovecan-core-sdcard.img(.xz) (+ netboot/, rootfs.tar)
#   ./sd.sh menuconfig       any Buildroot target: menuconfig, linux-menuconfig, groovecan-rebuild ...
#   ./sd.sh savedefconfig    write the config back to configs/groovecan_core_rpi4_defconfig
#   ./sd.sh flash /dev/sdX   write the image to a card in this machine (asks first)
#   ./sd.sh netboot          fill /srv/groovecan-core/{tftp,rootfs} from the build for network boot (sudo)
#   ./sd.sh shell            shell in the build container
#   ./sd.sh image            (re)build the container image only
#
# The build tree is big (10-15 GB), so it lives outside the repo: OUT, by default
# /data/devel/groovecan-br/core-sd. Downloads are shared with the Zero's build (zero2w/build/dl),
# and so is the Buildroot checkout (the zero2w/buildroot submodule).
set -euo pipefail

cd "$(dirname "$0")"
SD=$PWD
REPO=$(cd ../.. && pwd)
IMAGE=groovecan-core-sd:latest
OUT=${OUT:-/data/devel/groovecan-br/core-sd}
DL=${DL:-$REPO/zero2w/build/dl}
DEFCONFIG=groovecan_core_rpi4_defconfig
NETROOT=${NETROOT:-/srv/groovecan-core}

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
br() { ensure_image; run make -C /src/zero2w/buildroot O=/out BR2_EXTERNAL=/src/core/sd "$@"; }

collect() {
    # what is worth keeping from the build, next to this script (images/ is not in git)
    rm -rf images
    mkdir -p images
    cp "$OUT/images/sdcard.img" images/groovecan-core-sdcard.img
    cp -r "$OUT/images/netboot" images/netboot
    cp "$OUT/images/rootfs.tar" images/rootfs.tar
    # compressed, for Raspberry Pi Imager / balenaEtcher (they take .img.xz as it is)
    xz -T0 -6 -k -f images/groovecan-core-sdcard.img
    (cd images && sha256sum groovecan-core-sdcard.img groovecan-core-sdcard.img.xz rootfs.tar > SHA256SUMS)
    ls -lh images
}

case "${1:-build}" in
    image) image ;;
    shell) ensure_image; run bash ;;
    build)
        [ -f "$REPO/zero2w/buildroot/Makefile" ] || git -C "$REPO" submodule update --init zero2w/buildroot
        [ "$OUT/.config" -nt "configs/$DEFCONFIG" ] || br $DEFCONFIG
        # the app is built from the working tree: Buildroot cannot see edits there by itself
        [ -d "$OUT/build/groovecan-local" ] && br groovecan-rebuild
        br
        collect
        ;;
    savedefconfig) br savedefconfig BR2_DEFCONFIG=/src/core/sd/configs/$DEFCONFIG ;;
    flash)
        dev=${2:?usage: $0 flash /dev/sdX}
        [ -b "$dev" ] || { echo "$dev is not a block device" >&2; exit 1; }
        lsblk -o NAME,SIZE,MODEL,MOUNTPOINT "$dev"
        read -r -p "Write images/groovecan-core-sdcard.img to $dev, erasing it? [y/N] " ok
        [ "$ok" = y ] || exit 1
        sudo dd if=images/groovecan-core-sdcard.img of="$dev" bs=4M conv=fsync status=progress
        ;;
    netboot) sudo NETROOT="$NETROOT" SERIAL="${SERIAL:-}" "$SD/board/netboot/install.sh" "$SD/images" ;;
    *) br "$@" ;;
esac
