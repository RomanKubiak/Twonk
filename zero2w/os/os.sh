#!/usr/bin/env bash
# Buildroot system for the Pi Zero 2 W, booted over USB (rpiboot) by the Pi 3B.
#   ./os.sh                  build -> ../build/os/images/rpiboot/
#   ./os.sh menuconfig       buildroot / linux-menuconfig / busybox-menuconfig: any buildroot target
#   ./os.sh savedefconfig    write the config back to configs/groovecan_zero2w_defconfig
#   ./os.sh shell            shell in the build container
#   ./os.sh image            (re)build the container image only
#   ./os.sh setup HOST       one-time 3B setup: rpiboot service + USB network (sudo on HOST)
#   ./os.sh deploy HOST      copy images/rpiboot/ to HOST:/srv/zero2w/boot and reset the Zero
#   ./os.sh reset HOST       reset the Zero (RUN pad via the 3B's MCP23017)
# VARIANT=full ./os.sh ...   debug build with the stock bcm2711 kernel config, in ../build/os-full/
set -euo pipefail

cd "$(dirname "$0")/.."
IMAGE=groovecan-zero2w-os:latest
DEFCONFIG=groovecan_zero2w${VARIANT:+_$VARIANT}_defconfig
OUT=build/os${VARIANT:+-$VARIANT}
BOOT=$OUT/images/rpiboot

image() { podman build -t "$IMAGE" -f os/Containerfile os; }
ensure_image() { podman image exists "$IMAGE" || image; }
run() {
    local tty=; [ -t 0 ] && tty=-it
    podman run --rm $tty --userns=keep-id -v "$PWD":/src:Z -w /src -e BR2_DL_DIR=/src/build/dl "$IMAGE" "$@"
}
br() { ensure_image; run make -C buildroot O=/src/$OUT BR2_EXTERNAL=/src/os "$@"; }

case "${1:-build}" in
    image) image ;;
    shell) ensure_image; run bash ;;
    build)
        [ -f buildroot/Makefile ] || git submodule update --init buildroot
        [ $OUT/.config -nt os/configs/$DEFCONFIG ] || br $DEFCONFIG
        br
        ;;
    setup)
        host=${2:?usage: $0 setup user@host}
        scp os/rpiboot/setup.sh os/rpiboot/zero2w-rpiboot.service os/rpiboot/zero-reset "$host":/tmp/
        ssh -t "$host" 'sudo sh /tmp/setup.sh'
        ;;
    deploy)
        host=${2:?usage: $0 deploy user@host}
        [ -f $BOOT/Image ] || [ -f $BOOT/zImage ] || { echo "no $BOOT - run $0 first" >&2; exit 1; }
        # stop rpiboot while copying: a Zero that is mid-boot would get a mix of old and new files.
        # Starting the service resets the Zero (zero-reset), so it boots the new files right away.
        ssh "$host" 'sudo systemctl stop zero2w-rpiboot'
        rsync -rt --delete --rsync-path='sudo rsync' $BOOT/ "$host":/srv/zero2w/boot/
        ssh "$host" 'sudo systemctl start zero2w-rpiboot'
        ;;
    reset)
        ssh "${2:?usage: $0 reset user@host}" 'sudo zero-reset'
        ;;
    *) br "$@" ;;
esac
