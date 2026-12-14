#!/usr/bin/env bash
# Buildroot system for the Pi Zero 2 W, booted over USB (rpiboot) by the Pi 3B.
#   ./os.sh                  build -> ../build/os/images/rpiboot/
#   ./os.sh menuconfig       buildroot / linux-menuconfig / busybox-menuconfig: any buildroot target
#   ./os.sh savedefconfig    write the config back to configs/twonk_zero2w_defconfig
#   ./os.sh shell            shell in the build container
#   ./os.sh image            (re)build the container image only
#   ./os.sh setup HOST       one-time 3B setup: rpiboot service + USB network (sudo on HOST)
#   ./os.sh deploy HOST      copy images/rpiboot/ to HOST:/srv/zero2w/boot and reset the Zero
#   ./os.sh app HOST         hot-update just the visualizer app on the running Zero (no reflash)
#   ./os.sh shaders HOST     copy the repo's shaders/ to the running Zero and restart its app
#   ./os.sh reset HOST       reset the Zero (RUN pad via the 3B's MCP23017)
# VARIANT=full ./os.sh ...   debug build with the stock bcm2711 kernel config, in ../build/os-full/
# The ODROID-C2 runs Armbian instead: eyes/c2/armbian/install.sh builds and installs zeroapp on it.
set -euo pipefail

cd "$(dirname "$0")/.."
IMAGE=twonk-zero2w-os:latest
DEFCONFIG=twonk_zero2w${VARIANT:+_$VARIANT}_defconfig
OUT=build/os${VARIANT:+-$VARIANT}
DL=/src/build/dl
BOOT=$OUT/images/rpiboot

image() { podman build -t "$IMAGE" -f os/Containerfile os; }
ensure_image() { podman image exists "$IMAGE" || image; }
run() {
    local tty=; [ -t 0 ] && tty=-it
    podman run --rm $tty --userns=keep-id -v "$PWD":/src:Z -v "$PWD/../shaders":/shaders:ro,Z -w /src \
        -e BR2_DL_DIR="$DL" "$IMAGE" "$@"
}
br() { ensure_image; run make -C buildroot O=/src/$OUT BR2_EXTERNAL=/src/os "$@"; }
# a command on the running Zero, reached through the 3B over USB
zero() {
    local host=$1; shift
    ssh -o ConnectTimeout=8 -J "$host" root@10.55.0.2 "$@"
}
# Make the Zero's shader directory match the repo's eyes/shaders The Zero has no rsync.
push_shaders() {
    (cd ../shaders && tar --owner=0 --group=0 -cf - *.frag) | zero "$1" '
        set -e
        rm -rf /usr/share/zeroapp.new
        mkdir -p /usr/share/zeroapp.new /usr/share/zeroapp
        tar -C /usr/share/zeroapp.new -xf -
        rm -f /usr/share/zeroapp/*.frag
        mv /usr/share/zeroapp.new/*.frag /usr/share/zeroapp/
        rmdir /usr/share/zeroapp.new'
}
# Restart the visualizer. The killall is for images whose init script still calls the missing pkill.
restart_zeroapp() { zero "$1" '/etc/init.d/S90zeroapp stop; killall zeroapp 2>/dev/null; sleep 1; /etc/init.d/S90zeroapp start </dev/null >/dev/null 2>&1' </dev/null; }   # the daemon must not hold the session open

case "${1:-build}" in
    image) image ;;
    shell) ensure_image; run bash ;;
    build)
        [ -f buildroot/Makefile ] || git submodule update --init buildroot
        [ $OUT/.config -nt os/configs/$DEFCONFIG ] || br $DEFCONFIG
        br zeroapp-rebuild    # buildroot notices edits neither in src/ nor shaders/ by itself (reinstall would not recompile)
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
        ssh "$host" 'sudo systemctl stop zero2w-rpiboot; sudo mkdir -p /srv/zero2w/boot'
        rsync -rt --delete --rsync-path='sudo rsync' $BOOT/ "$host":/srv/zero2w/boot/
        ssh "$host" 'sudo systemctl start zero2w-rpiboot'
        ;;
    app)
        # Hot-update the visualizer without rebuilding/reflashing the image: cross-compile
        # just the app against the staging sysroot, push it to the running Zero (reached
        # through the 3B over USB at 10.55.0.2) and restart its supervisor.
        host=${2:?usage: $0 app user@host}
        # staging is a symlink to a container path (/src/...), so check the sysroot it points at
        ls -d "$OUT"/host/*/sysroot/usr/include/EGL >/dev/null 2>&1 || { echo "no staging - run '$0' (full build) first" >&2; exit 1; }
        ensure_image
        run sh -c '
            set -e
            CC=$(ls '"$OUT"'/host/bin/*-gcc | head -1)
            mkdir -p '"$OUT"'/images
            "$CC" -O2 -std=gnu11 -Wall -Wextra \
                -I'"$OUT"'/staging/usr/include -I'"$OUT"'/staging/usr/include/libdrm \
                -L'"$OUT"'/staging/usr/lib -Wl,-rpath-link,'"$OUT"'/staging/usr/lib \
                -o '"$OUT"'/images/zeroapp src/main.c \
                -lEGL -lGLESv2 -lgbm -ldrm -lm
        '
        # the Zero has no rsync: stream over ssh, writing the binary beside the running one
        # and renaming it into place (overwriting a running executable fails "text file busy")
        zero "$host" 'cat > /usr/bin/zeroapp.new && chmod 755 /usr/bin/zeroapp.new && mv /usr/bin/zeroapp.new /usr/bin/zeroapp' < "$OUT/images/zeroapp"
        push_shaders "$host"
        restart_zeroapp "$host"
        echo "zeroapp hot-updated on the Zero"
        ;;
    shaders)
        # the restart reloads the running shader too; the 3B selects its shader again within seconds
        host=${2:?usage: $0 shaders user@host}
        push_shaders "$host"
        restart_zeroapp "$host"
        echo "shaders copied to the Zero: $(ls ../shaders/*.frag | wc -l) files"
        ;;
    reset)
        ssh "${2:?usage: $0 reset user@host}" 'sudo zero-reset'
        ;;
    *) br "$@" ;;
esac
