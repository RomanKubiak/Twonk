#!/usr/bin/env bash
# Buildroot system for the Pi Zero 2 W, booted over USB (rpiboot) by the Pi 3B.
#   ./os.sh                  build -> ../build/os/images/rpiboot/
#   ./os.sh menuconfig       buildroot / linux-menuconfig / busybox-menuconfig: any buildroot target
#   ./os.sh savedefconfig    write the config back to configs/groovecan_zero2w_defconfig
#   ./os.sh shell            shell in the build container
#   ./os.sh image            (re)build the container image only
#   ./os.sh setup HOST       one-time 3B setup: rpiboot service + USB network (sudo on HOST)
#   ./os.sh deploy HOST      copy images/rpiboot/ to HOST:/srv/zero2w/boot and reset the Zero
#   ./os.sh app HOST         hot-update just the visualizer app on the running Zero (no reflash)
#   ./os.sh shaders HOST     copy the repo's shaders/ to the running Zero and restart its app
#   ./os.sh reset HOST       reset the Zero (RUN pad via the 3B's MCP23017)
# VARIANT=full ./os.sh ...   debug build with the stock bcm2711 kernel config, in ../build/os-full/
# The C2 runs Armbian (zero2w/armbian/install.sh builds and installs zeroapp on it). The C2
# variant below is kept but not used: its image never booted on the C2.
# VARIANT=c2 ./os.sh ...     the ODROID-C2 system, in /data/devel/groovecan-br/c2/out/ (C2_BUILD=...) (images/groovecan-c2.img for
#                            the card or eMMC, images/c2net/ for the core's TFTP server)
#   VARIANT=c2 ./os.sh setup HOST     one-time: TFTP server on the core (HOST) serving /srv/tftp
#   VARIANT=c2 ./os.sh deploy HOST    copy images/c2net/ to HOST:/srv/tftp/c2; the C2 gets it
#                                     on its next boot (C2=addr also refreshes the card and reboots it)
#   C2=addr VARIANT=c2 ./os.sh app|shaders HOST   as for the Zero, the C2 reached directly
set -euo pipefail

cd "$(dirname "$0")/.."
IMAGE=groovecan-zero2w-os:latest
DEFCONFIG=groovecan_zero2w${VARIANT:+_$VARIANT}_defconfig
[ "${VARIANT:-}" = c2 ] && DEFCONFIG=groovecan_c2_defconfig
OUT=build/os${VARIANT:+-$VARIANT}
DL=/src/build/dl
EXTRA=()
# the C2 builds on /data/devel (the root disk is full); same path inside the container
if [ "${VARIANT:-}" = c2 ]; then
    C2_BUILD=${C2_BUILD:-/data/devel/groovecan-br/c2}
    mkdir -p "$C2_BUILD/out" "$C2_BUILD/dl"
    OUT=$C2_BUILD/out DL=$C2_BUILD/dl EXTRA=(-v "$C2_BUILD:$C2_BUILD:Z")
fi
BOOT=$OUT/images/rpiboot

image() { podman build -t "$IMAGE" -f os/Containerfile os; }
ensure_image() { podman image exists "$IMAGE" || image; }
run() {
    local tty=; [ -t 0 ] && tty=-it
    podman run --rm $tty --userns=keep-id -v "$PWD":/src:Z -v "$PWD/../shaders":/shaders:ro,Z -w /src \
        "${EXTRA[@]}" -e BR2_DL_DIR="$DL" "$IMAGE" "$@"
}
br() { ensure_image; run make -C buildroot O="$( [ "${OUT#/}" != "$OUT" ] && echo "$OUT" || echo "/src/$OUT")" BR2_EXTERNAL=/src/os "$@"; }
# a command on the running Zero, reached through the 3B over USB
zero() {
    local host=$1; shift
    if [ "${VARIANT:-}" = c2 ]; then ssh -o ConnectTimeout=8 root@"${C2:?set C2=the C2s address}" "$@"
    else ssh -o ConnectTimeout=8 -J "$host" root@10.55.0.2 "$@"; fi
}
# Make the Zero's shader directory match the repo's shaders/. The Zero has no rsync.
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
        if [ "${VARIANT:-}" = c2 ]; then
            # tftpd-hpa serving /srv/tftp (read only) - what the C2's U-Boot loads at boot. IPv4 only:
            # on [::]:69 every transfer fails with "Address family not supported"
            ssh -t "$host" 'sudo apt-get install -y tftpd-hpa && sudo mkdir -p /srv/tftp/c2 &&
                sudo sed -i "s|^TFTP_DIRECTORY=.*|TFTP_DIRECTORY=\"/srv/tftp\"|" /etc/default/tftpd-hpa &&
                sudo sed -i -e "s|^TFTP_ADDRESS=.*|TFTP_ADDRESS=\"0.0.0.0:69\"|" \
                    -e "s|^TFTP_OPTIONS=.*|TFTP_OPTIONS=\"--secure -4\"|" /etc/default/tftpd-hpa &&
                sudo systemctl enable --now tftpd-hpa && sudo systemctl restart tftpd-hpa'
            exit 0
        fi
        scp os/rpiboot/setup.sh os/rpiboot/zero2w-rpiboot.service os/rpiboot/zero-reset "$host":/tmp/
        ssh -t "$host" 'sudo sh /tmp/setup.sh'
        ;;
    deploy)
        host=${2:?usage: $0 deploy user@host}
        if [ "${VARIANT:-}" = c2 ]; then
            [ -f $OUT/images/c2net/Image ] || { echo "no $OUT/images/c2net - run VARIANT=c2 $0 first" >&2; exit 1; }
            ssh "$host" 'sudo mkdir -p /srv/tftp/c2.new'
            rsync -rt --delete --rsync-path='sudo rsync' $OUT/images/c2net/ "$host":/srv/tftp/c2.new/
            ssh "$host" 'cd /srv/tftp && sudo rm -rf c2.old && { [ ! -d c2 ] || sudo mv c2 c2.old; } && sudo mv c2.new c2'
            if [ -n "${C2:-}" ]; then
                zero "$host" 'c2-update && reboot' </dev/null
                echo "C2 card updated, rebooting into the new system"
            else
                echo "on the core; the C2 boots it next time (C2=addr $0 deploy HOST also updates its card and reboots it)"
            fi
            exit 0
        fi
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
