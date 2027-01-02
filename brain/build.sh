#!/usr/bin/env bash
# Build the twonk core app (Pi 3B touch UI) inside the pinned podman image.
#   ./build.sh                     cross build (aarch64)  -> build/aarch64/twonk
#   ./build.sh debug               cross build, Debug
#   ./build.sh host                native x86_64 build    -> build/host/twonk (run on the desktop)
#   ./build.sh screenshot [ARGS]   host build, render headless -> build/screenshot.png
#   ./build.sh try-arm [ARGS]      run the cross build here, under qemu, headless -> build/arm.png; before a deploy
#   ./build.sh deploy HOST [run]   copy to HOST:~/twonk (and run it fullscreen on KMS/DRM)
#   ./build.sh gdbserver HOST [port]  debug build -> deploy -> run under gdbserver (default :2345)
#                                     for the VS Code "Debug core on Pi" launch config
#   ./build.sh install-service HOST   start the app at boot (twonk.service, restarts on crash)
#   ./build.sh deploy-blemidi HOST    install the BLE MIDI peripheral bridge on the Pi
#   ./build.sh install-mixer-console HOST   the mixer's serial console to the journal (crash reports)
#   ./build.sh install-media HOST  mount the media drive again whenever it comes back (USB)
#   ./build.sh install-share HOST  the files on the network: \\HOST\twonk (scripture/brain/share.md)
#   ./build.sh strip-on HOST       the 8.8" DSI strip: its driver from the next boot (connect the panel
#                                  first: without it the brain boots with no picture on any screen)
#   ./build.sh strip-off HOST      ... and off again
#   ./build.sh clean               remove build/
#   ./build.sh shell               interactive shell in the build container
#   ./build.sh image               (re)build the container image only
set -euo pipefail

cd "$(dirname "$0")"
IMAGE=twonk-core-build:latest

image() { podman build -t "$IMAGE" -f Containerfile .; }
ensure_image() { podman image exists "$IMAGE" || image; }
run() {
    local tty=; [ -t 0 ] && tty=-it
    # ../limbs/odyssey and ../limbs/evolver are mounted read-only because the synth protocol and
    # parameter table headers are shared with the firmware rather than copied.
    podman run --rm $tty --userns=keep-id -v "$PWD":/src:Z \
        -v "$PWD/../limbs/odyssey":/odyssey:Z,ro -v "$PWD/../limbs/evolver":/evolver:Z,ro -v "$PWD/../limbs/mangler":/mangler:Z,ro -v "$PWD/mixer":/mixer:Z,ro -v "$PWD/../food":/food:Z,ro -v "$PWD/ctrlr6":/ctrlr6:Z,ro -w /src "$@"
}
submodules() { [ -f third_party/imgui/imgui.h ] || git submodule update --init third_party/imgui; }

cross() {
    submodules
    ensure_image
    run "$IMAGE" bash -c "cmake -S . -B build/aarch64 -G Ninja -DCMAKE_BUILD_TYPE=$1 \
                -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-aarch64.cmake \
             && cmake --build build/aarch64 && file build/aarch64/twonk"
}

host() {
    submodules
    ensure_image
    run "$IMAGE" bash -c "cmake -S . -B build/host -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build/host"
}

case "${1:-release}" in
    image) image ;;
    clean) rm -rf build ;;
    shell) ensure_image; run "$IMAGE" bash ;;
    release) cross Release ;;
    debug) cross Debug ;;
    host) host ;;
    screenshot)
        shift
        host
        # dummy video driver + software renderer: no display needed
        # TWONK_IDCHECK=1 ./build.sh screenshot ...: ImGui ID conflicts reported on stderr
        run -e SDL_VIDEODRIVER=dummy -e SDL_RENDER_DRIVER=software ${TWONK_IDCHECK:+-e TWONK_IDCHECK=1} ${TWONK_TYPE:+-e "TWONK_TYPE=$TWONK_TYPE"} ${TWONK_ACID_AVR:+-e TWONK_ACID_AVR=1} ${TWONK_AVR_SEQ:+-e TWONK_AVR_SEQ=1} ${TWONK_AVR_PRESET:+-e TWONK_AVR_PRESET=$TWONK_AVR_PRESET} ${TWONK_AVR_LIST:+-e TWONK_AVR_LIST=1} ${TWONK_ACID_MANGLER:+-e TWONK_ACID_MANGLER=1} ${TWONK_MANGLER_SEQ:+-e TWONK_MANGLER_SEQ=1} ${TWONK_MANGLER_PRESET:+-e TWONK_MANGLER_PRESET=$TWONK_MANGLER_PRESET} ${TWONK_MANGLER_EDIT:+-e "TWONK_MANGLER_EDIT=$TWONK_MANGLER_EDIT"} ${TWONK_CHIP_SLOT:+-e TWONK_CHIP_SLOT=$TWONK_CHIP_SLOT} ${TWONK_ESQ_VIEW:+-e TWONK_ESQ_VIEW=$TWONK_ESQ_VIEW} ${TWONK_CTRLR_DEVICE:+-e TWONK_CTRLR_DEVICE=$TWONK_CTRLR_DEVICE} ${TWONK_CTRLR_PAGE:+-e TWONK_CTRLR_PAGE=$TWONK_CTRLR_PAGE} ${TWONK_CTRLR_TREE:+-e TWONK_CTRLR_TREE=1} ${TWONK_PATHS:+-e TWONK_PATHS=1} ${TWONK_CTRLR_VARS:+-e TWONK_CTRLR_VARS=$TWONK_CTRLR_VARS} ${TWONK_LOOP_CASSETTE:+-e TWONK_LOOP_CASSETTE=1} ${TWONK_SLICER_DEMO:+-e TWONK_SLICER_DEMO=1} ${TWONK_CTRLR_LOOK:+-e TWONK_CTRLR_LOOK=$TWONK_CTRLR_LOOK} ${TWONK_DRONE_SWARM:+-e TWONK_DRONE_SWARM=1} ${TWONK_SCHALTWERK_MENU:+-e TWONK_SCHALTWERK_MENU=$TWONK_SCHALTWERK_MENU} ${TWONK_ACID_PROONE:+-e TWONK_ACID_PROONE=1} ${TWONK_ACID_MC202:+-e TWONK_ACID_MC202=1} ${TWONK_ACID_WASP:+-e TWONK_ACID_WASP=1} ${TWONK_ACID_PIF:+-e TWONK_ACID_PIF=1} ${TWONK_ACID_LAIKA:+-e TWONK_ACID_LAIKA=1} ${TWONK_ACID_LAMA:+-e TWONK_ACID_LAMA=1} ${TWONK_ACID_VCS3:+-e TWONK_ACID_VCS3=1} ${TWONK_VCS3_SEQ:+-e TWONK_VCS3_SEQ=1} ${TWONK_VCS3_DEMO:+-e TWONK_VCS3_DEMO=$TWONK_VCS3_DEMO} ${TWONK_LAMA_SEQ:+-e TWONK_LAMA_SEQ=1} ${TWONK_LAMA_DEMO:+-e TWONK_LAMA_DEMO=$TWONK_LAMA_DEMO} ${TWONK_ROLL_DEMO:+-e TWONK_ROLL_DEMO=$TWONK_ROLL_DEMO} ${TWONK_POLY_LOWER:+-e TWONK_POLY_LOWER=$TWONK_POLY_LOWER} ${TWONK_PIF_SEQ:+-e TWONK_PIF_SEQ=1} ${TWONK_PROONE_SEQ:+-e TWONK_PROONE_SEQ=1} ${TWONK_WASP_SEQ:+-e TWONK_WASP_SEQ=1} ${TWONK_KEYS_DEMO:+-e TWONK_KEYS_DEMO=1} ${TWONK_DRONE_PARTIALS:+-e TWONK_DRONE_PARTIALS=1} ${TWONK_PARTIALS_DEMO:+-e TWONK_PARTIALS_DEMO=1} ${TWONK_THERMAL_DEMO:+-e TWONK_THERMAL_DEMO=1} ${TWONK_PAD_DEMO:+-e TWONK_PAD_DEMO=1} ${TWONK_ROUTING_MIDI:+-e TWONK_ROUTING_MIDI=1} ${TWONK_ROUTING_MONITOR:+-e TWONK_ROUTING_MONITOR=1} ${TWONK_DRUM_TABS:+-e TWONK_DRUM_TABS=$TWONK_DRUM_TABS} ${TWONK_DRAG:+-e "TWONK_DRAG=$TWONK_DRAG"} ${TWONK_KEY_NAMES:+-e TWONK_KEY_NAMES=1} ${TWONK_STRIP:+-e TWONK_STRIP=$TWONK_STRIP} ${TWONK_GAME_DEMO:+-e TWONK_GAME_DEMO=1} ${TWONK_DRUM_MODELS:+-e TWONK_DRUM_MODELS=1} "$IMAGE" \
            build/host/twonk --screenshot build/screenshot.bmp "$@"
        if command -v convert >/dev/null; then
            convert build/screenshot.bmp build/screenshot.png && echo "build/screenshot.png"
        fi
        ;;
    try-arm)
        shift
        [ -f build/aarch64/twonk ] || cross Release
        # needs qemu-user with binfmt on this machine (Debian: qemu-user-binfmt); the image has the arm64 libraries
        rm -f build/arm.bmp
        # the TWONK_... switches of the pictures (scripture/tools/shots.txt) go along
        run -e SDL_VIDEODRIVER=dummy -e SDL_RENDER_DRIVER=software $(env | sed -n 's/^\(TWONK_[A-Z0-9_]*\)=.*/-e \1/p') "$IMAGE" \
            build/aarch64/twonk --screenshot build/arm.bmp "$@" 2>&1 | grep -vE 'ALSA lib|MidiInAlsa|^$' || true
        [ -s build/arm.bmp ] || { echo "the ARM build did not get as far as a picture" >&2; exit 1; }
        if command -v convert >/dev/null; then convert build/arm.bmp build/arm.png; fi
        echo "the ARM build runs: build/arm.png"
        ;;
    deploy)
        host=${2:?usage: $0 deploy user@host [run]}
        [ -f build/aarch64/twonk ] || cross Release
        rsync -a build/aarch64/twonk build/aarch64/fonts build/aarch64/cells "$host":twonk/
        # the machines' ROMs (the CHIP page's ESQ-1), from the repo's food/roms
        [ -d ../food/roms ] && rsync -a --exclude 'EPROM Pack*' ../food/roms/ "$host":twonk/roms/
        # the CTRLR page's device files, each a directory with its JSON and resources
        rsync -a --delete ctrlr6/ "$host":twonk/ctrlr6/
        # SFZ instrument packs (generated from the zips by samples/tools/build_packs.py) so
        # sample-source tracks have their samples next to the binary
        if [ -d samples/packs ]; then
            rsync -a --delete samples/packs/ "$host":twonk/packs/
            # ... and onto the media drive when it is there (the app reads them from it, much
            # faster than the SD card); the copy above is what it falls back to without it
            media=${TWONK_MEDIA:-/media/ssd/twonk}
            if ssh "$host" "mountpoint -q '$(dirname "$media")' && test -w '$media'"; then
                rsync -a --delete samples/packs/ "$host":"$media"/packs/
            else
                echo "note: no media drive at $media on $host - packs only on the SD card" >&2
            fi
        else
            echo "note: samples/packs missing - run samples/tools/build_packs.py to deploy samples" >&2
        fi
        # the boot service holds the display; restart it with the new binary
        ssh "$host" 'systemctl is-enabled -q twonk 2>/dev/null && sudo systemctl restart twonk || true'
        if [ "${3:-}" = run ]; then
            # when it is stopped (Ctrl-C included) the boot service takes the screen back
            ssh -t "$host" 'trap : INT; sudo systemctl stop twonk 2>/dev/null; cd twonk && SDL_VIDEODRIVER=kmsdrm TWONK_OSC_TARGET=auto ./twonk --fullscreen; systemctl is-enabled -q twonk 2>/dev/null && sudo systemctl start twonk'
        fi
        ;;
    gdbserver)
        host=${2:?usage: $0 gdbserver user@host [port]}
        port=${3:-2345}
        cross Debug
        rsync -a build/aarch64/twonk build/aarch64/fonts build/aarch64/cells "$host":twonk/
        ssh "$host" "command -v gdbserver >/dev/null || { echo 'install it on the Pi: sudo apt install gdbserver' >&2; exit 1; }" || exit 1
        # free the display and any stale server, then run the app under gdbserver on KMS/DRM
        echo "gdbserver on $host:$port - attach with the VS Code 'Debug core on Pi' config"
        ssh -t "$host" "sudo systemctl stop twonk 2>/dev/null; pkill -x gdbserver 2>/dev/null; \
            cd twonk && SDL_VIDEODRIVER=kmsdrm gdbserver :$port ./twonk --fullscreen"
        ;;
    install-service)
        host=${2:?usage: $0 install-service user@host}
        scp twonk.service "$host":/tmp/
        ssh "$host" 'sudo install -m 644 /tmp/twonk.service /etc/systemd/system/ && sudo systemctl daemon-reload \
            && pkill -x twonk; sudo systemctl enable --now twonk && systemctl --no-pager status twonk | head -5'
        ;;
    strip-on|strip-off)
        mode=$1
        host=${2:?usage: $0 $mode user@host}
        scp os/etc/udev/rules.d/90-twonk-backlight.rules "$host":/tmp/
        ssh "$host" "MODE=$mode sh -s" <<'REMOTE'
set -e
cfg=/boot/firmware/config.txt
line=dtoverlay=vc4-kms-dsi-waveshare-panel,8_8_inch
sudo install -m 644 /tmp/90-twonk-backlight.rules /etc/udev/rules.d/ && sudo udevadm control --reload
if [ "$MODE" = strip-on ]; then
    [ -f /boot/firmware/overlays/vc4-kms-dsi-waveshare-panel.dtbo ] || { echo "no such overlay in this kernel package" >&2; exit 1; }
    if grep -qxF "$line" "$cfg"; then echo "already on"; exit 0; fi
    sudo cp "$cfg" "$cfg.before-strip"
    printf '[all]\n%s\n' "$line" | sudo tee -a "$cfg" > /dev/null
    echo "on from the next boot. Power off, connect the panel to the DISPLAY (DSI) port, power on."
    echo "With this on and no panel connected, no screen gets a picture: undo with strip-off over SSH."
else
    sudo sed -i "\|^$line\$|d" "$cfg"
    echo "off from the next boot"
fi
sync
REMOTE
        ;;
    install-mixer-console)
        host=${2:?usage: $0 install-mixer-console user@host}
        scp os/etc/systemd/system/twonk-mixer-console.service "$host":/tmp/
        ssh "$host" 'sudo install -m 644 /tmp/twonk-mixer-console.service /etc/systemd/system/ && sudo systemctl daemon-reload \
            && sudo systemctl enable twonk-mixer-console && sudo systemctl restart twonk-mixer-console \
            && sleep 6 && journalctl -t mixer -n 3 --no-pager'
        ;;
    install-media)
        host=${2:?usage: $0 install-media user@host}
        scp os/usr/local/sbin/twonk-media os/etc/systemd/system/twonk-media.service os/etc/udev/rules.d/91-twonk-media.rules "$host":/tmp/
        ssh "$host" 'sudo install -m 755 /tmp/twonk-media /usr/local/sbin/ && sudo install -m 644 /tmp/twonk-media.service /etc/systemd/system/ \
            && sudo install -m 644 /tmp/91-twonk-media.rules /etc/udev/rules.d/ && sudo systemctl daemon-reload && sudo udevadm control --reload \
            && sudo systemctl start twonk-media && findmnt /media/ssd'
        ;;
    install-share)
        host=${2:?usage: $0 install-share user@host}
        ssh "$host" 'mkdir -p /tmp/twonk-share'
        scp os/etc/samba/smb.conf os/etc/systemd/system/smbd.service.d/twonk.conf os/srv/twonk/README.txt os/usr/local/sbin/twonk-share "$host":/tmp/twonk-share/
        ssh "$host" 'cd /tmp/twonk-share && sudo install -D -m 644 smb.conf /etc/samba/smb.conf && sudo install -D -m 644 twonk.conf /etc/systemd/system/smbd.service.d/twonk.conf \
            && sudo install -D -m 644 README.txt /srv/twonk/README.txt && sudo install -m 755 twonk-share /usr/local/sbin/ && sudo twonk-share'
        ;;
    deploy-blemidi)
        host=${2:?usage: $0 deploy-blemidi user@host}
        ssh "$host" 'mkdir -p /tmp/twonk-blemidi'
        scp tools/ble-midi/ble_midi_bridge.py tools/ble-midi/twonk-blemidi.service \
            tools/ble-midi/install.sh "$host":/tmp/twonk-blemidi/
        ssh "$host" 'chmod +x /tmp/twonk-blemidi/install.sh && /tmp/twonk-blemidi/install.sh'
        ;;
    *) sed -n '2,19p' "$0"; exit 1 ;;
esac
