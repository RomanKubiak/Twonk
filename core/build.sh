#!/usr/bin/env bash
# Build the groovecan core app (Pi 3B touch UI) inside the pinned podman image.
#   ./build.sh                     cross build (aarch64)  -> build/aarch64/groovecan
#   ./build.sh debug               cross build, Debug
#   ./build.sh host                native x86_64 build    -> build/host/groovecan (run on the desktop)
#   ./build.sh screenshot [ARGS]   host build, render headless -> build/screenshot.png
#   ./build.sh deploy HOST [run]   copy to HOST:~/groovecan (and run it fullscreen on KMS/DRM)
#   ./build.sh gdbserver HOST [port]  debug build -> deploy -> run under gdbserver (default :2345)
#                                     for the VS Code "Debug core on Pi" launch config
#   ./build.sh install-service HOST   start the app at boot (groovecan.service, restarts on crash)
#   ./build.sh deploy-blemidi HOST    install the BLE MIDI peripheral bridge on the Pi
#   ./build.sh clean               remove build/
#   ./build.sh shell               interactive shell in the build container
#   ./build.sh image               (re)build the container image only
set -euo pipefail

cd "$(dirname "$0")"
IMAGE=groovecan-core-build:latest

image() { podman build -t "$IMAGE" -f Containerfile .; }
ensure_image() { podman image exists "$IMAGE" || image; }
run() {
    local tty=; [ -t 0 ] && tty=-it
    # ../odyssey is mounted read-only because the synth protocol and parameter
    # table headers are shared with the firmware rather than copied.
    podman run --rm $tty --userns=keep-id -v "$PWD":/src:Z \
        -v "$PWD/../odyssey":/odyssey:Z,ro -v "$PWD/../evolver":/evolver:Z,ro -v "$PWD/../mixer":/mixer:Z,ro -v "$PWD/../resources":/resources:Z,ro -v "$PWD/../ctrlr6":/ctrlr6:Z,ro -w /src "$@"
}
submodules() { [ -f third_party/imgui/imgui.h ] || git submodule update --init third_party/imgui; }

cross() {
    submodules
    ensure_image
    run "$IMAGE" bash -c "cmake -S . -B build/aarch64 -G Ninja -DCMAKE_BUILD_TYPE=$1 \
                -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-aarch64.cmake \
             && cmake --build build/aarch64 && file build/aarch64/groovecan"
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
        # GROOVECAN_IDCHECK=1 ./build.sh screenshot ...: ImGui ID conflicts reported on stderr
        run -e SDL_VIDEODRIVER=dummy -e SDL_RENDER_DRIVER=software ${GROOVECAN_IDCHECK:+-e GROOVECAN_IDCHECK=1} ${GROOVECAN_CHIP_SLOT:+-e GROOVECAN_CHIP_SLOT=$GROOVECAN_CHIP_SLOT} ${GROOVECAN_ESQ_VIEW:+-e GROOVECAN_ESQ_VIEW=$GROOVECAN_ESQ_VIEW} ${GROOVECAN_CTRLR_DEVICE:+-e GROOVECAN_CTRLR_DEVICE=$GROOVECAN_CTRLR_DEVICE} ${GROOVECAN_CTRLR_PAGE:+-e GROOVECAN_CTRLR_PAGE=$GROOVECAN_CTRLR_PAGE} ${GROOVECAN_CTRLR_TREE:+-e GROOVECAN_CTRLR_TREE=1} ${GROOVECAN_CTRLR_VARS:+-e GROOVECAN_CTRLR_VARS=$GROOVECAN_CTRLR_VARS} ${GROOVECAN_LOOP_CASSETTE:+-e GROOVECAN_LOOP_CASSETTE=1} ${GROOVECAN_CTRLR_LOOK:+-e GROOVECAN_CTRLR_LOOK=$GROOVECAN_CTRLR_LOOK} ${GROOVECAN_DRONE_SWARM:+-e GROOVECAN_DRONE_SWARM=1} ${GROOVECAN_SEQ_SCHALTWERK:+-e GROOVECAN_SEQ_SCHALTWERK=1} ${GROOVECAN_SCHALTWERK_MENU:+-e GROOVECAN_SCHALTWERK_MENU=$GROOVECAN_SCHALTWERK_MENU} ${GROOVECAN_ACID_PROONE:+-e GROOVECAN_ACID_PROONE=1} ${GROOVECAN_ACID_MC202:+-e GROOVECAN_ACID_MC202=1} ${GROOVECAN_ACID_WASP:+-e GROOVECAN_ACID_WASP=1} ${GROOVECAN_ACID_PIF:+-e GROOVECAN_ACID_PIF=1} ${GROOVECAN_ACID_LAIKA:+-e GROOVECAN_ACID_LAIKA=1} ${GROOVECAN_PIF_SEQ:+-e GROOVECAN_PIF_SEQ=1} ${GROOVECAN_PROONE_SEQ:+-e GROOVECAN_PROONE_SEQ=1} ${GROOVECAN_WASP_SEQ:+-e GROOVECAN_WASP_SEQ=1} ${GROOVECAN_DRONE_PARTIALS:+-e GROOVECAN_DRONE_PARTIALS=1} ${GROOVECAN_PARTIALS_DEMO:+-e GROOVECAN_PARTIALS_DEMO=1} ${GROOVECAN_ROUTING_MIDI:+-e GROOVECAN_ROUTING_MIDI=1} ${GROOVECAN_ROUTING_MONITOR:+-e GROOVECAN_ROUTING_MONITOR=1} ${GROOVECAN_DRUM_TABS:+-e GROOVECAN_DRUM_TABS=$GROOVECAN_DRUM_TABS} ${GROOVECAN_KEY_NAMES:+-e GROOVECAN_KEY_NAMES=1} "$IMAGE" \
            build/host/groovecan --screenshot build/screenshot.bmp "$@"
        if command -v convert >/dev/null; then
            convert build/screenshot.bmp build/screenshot.png && echo "build/screenshot.png"
        fi
        ;;
    deploy)
        host=${2:?usage: $0 deploy user@host [run]}
        [ -f build/aarch64/groovecan ] || cross Release
        rsync -a build/aarch64/groovecan build/aarch64/fonts "$host":groovecan/
        # the machines' ROMs (the CHIP page's ESQ-1), from the repo's resources/roms
        [ -d ../resources/roms ] && rsync -a ../resources/roms/ "$host":groovecan/roms/
        # the CTRLR page's device files, each a directory with its JSON and resources
        rsync -a --delete ../ctrlr6/ "$host":groovecan/ctrlr6/
        # SFZ instrument packs (generated from the zips by samples/tools/build_packs.py) so
        # sample-source tracks have their samples next to the binary
        if [ -d ../samples/packs ]; then
            rsync -a --delete ../samples/packs/ "$host":groovecan/packs/
            # ... and onto the media drive when it is there (the app reads them from it, much
            # faster than the SD card); the copy above is what it falls back to without it
            media=${GROOVECAN_MEDIA:-/media/ssd/groovecan}
            if ssh "$host" "mountpoint -q '$(dirname "$media")' && test -w '$media'"; then
                rsync -a --delete ../samples/packs/ "$host":"$media"/packs/
            else
                echo "note: no media drive at $media on $host - packs only on the SD card" >&2
            fi
        else
            echo "note: ../samples/packs missing - run samples/tools/build_packs.py to deploy samples" >&2
        fi
        # the boot service holds the display; restart it with the new binary
        ssh "$host" 'systemctl is-enabled -q groovecan 2>/dev/null && sudo systemctl restart groovecan || true'
        if [ "${3:-}" = run ]; then
            # when it is stopped (Ctrl-C included) the boot service takes the screen back
            ssh -t "$host" 'trap : INT; sudo systemctl stop groovecan 2>/dev/null; cd groovecan && SDL_VIDEODRIVER=kmsdrm GROOVECAN_OSC_TARGET=10.55.0.2:8000 ./groovecan --fullscreen; systemctl is-enabled -q groovecan 2>/dev/null && sudo systemctl start groovecan'
        fi
        ;;
    gdbserver)
        host=${2:?usage: $0 gdbserver user@host [port]}
        port=${3:-2345}
        cross Debug
        rsync -a build/aarch64/groovecan build/aarch64/fonts "$host":groovecan/
        ssh "$host" "command -v gdbserver >/dev/null || { echo 'install it on the Pi: sudo apt install gdbserver' >&2; exit 1; }" || exit 1
        # free the display and any stale server, then run the app under gdbserver on KMS/DRM
        echo "gdbserver on $host:$port - attach with the VS Code 'Debug core on Pi' config"
        ssh -t "$host" "sudo systemctl stop groovecan 2>/dev/null; pkill -x gdbserver 2>/dev/null; \
            cd groovecan && SDL_VIDEODRIVER=kmsdrm gdbserver :$port ./groovecan --fullscreen"
        ;;
    install-service)
        host=${2:?usage: $0 install-service user@host}
        scp groovecan.service "$host":/tmp/
        ssh "$host" 'sudo install -m 644 /tmp/groovecan.service /etc/systemd/system/ && sudo systemctl daemon-reload \
            && pkill -x groovecan; sudo systemctl enable --now groovecan && systemctl --no-pager status groovecan | head -5'
        ;;
    deploy-blemidi)
        host=${2:?usage: $0 deploy-blemidi user@host}
        ssh "$host" 'mkdir -p /tmp/groovecan-blemidi'
        scp tools/ble-midi/ble_midi_bridge.py tools/ble-midi/groovecan-blemidi.service \
            tools/ble-midi/install.sh "$host":/tmp/groovecan-blemidi/
        ssh "$host" 'chmod +x /tmp/groovecan-blemidi/install.sh && /tmp/groovecan-blemidi/install.sh'
        ;;
    *) sed -n '2,13p' "$0"; exit 1 ;;
esac
