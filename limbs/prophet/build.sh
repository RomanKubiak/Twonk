#!/usr/bin/env bash
# Build the prophet (Prophet VS) RP2350 firmware inside the pinned podman image.
#   ./build.sh            Release build -> build/prophet.uf2 (Waveshare RP2350-Touch-LCD-2.8;
#                         PROPHET_BOARD=pico_plus2 ./build.sh for the Pico Plus 2 + PCM5102)
#   ./build.sh debug      Debug build
#   ./build.sh test       host tests (test/): MIDI parser, controller, engine render
#   ./build.sh panel      the core's Ctrlr panel: ../../brain/ctrlr6/prophet-vs/prophet-vs.json
#   ./build.sh clean      remove build/ and build-host/
#   ./build.sh shell      interactive shell in the build container
#   ./build.sh image      (re)build the container image only
#
# Your own files in roms/ (Prophet VS ROM, Behringer Pro VS Mini firmware, .syx banks) are picked
# up at configure time; see roms/README.md. Without them it builds from the repository alone.
set -euo pipefail

cd "$(dirname "$0")"
IMAGE=twonk-prophet-build:latest
BUILD_DIR=build

[ -f upstream/instruments/PicoFaceVS/src/provs_engine.cpp ] ||
    git -C ../.. submodule update --init limbs/prophet/upstream

image() {
    podman image exists twonk-odyssey-build:latest || ../odyssey/build.sh image   # the base
    podman build -t "$IMAGE" -f Containerfile .
}
ensure_image() { podman image exists "$IMAGE" || image; }
run() { local tty=; [ -t 0 ] && tty=-it; podman run --rm $tty --userns=keep-id -v "$PWD":/src:Z -w /src "$IMAGE" "$@"; }

case "${1:-release}" in
    image) image ;;
    clean) rm -rf "$BUILD_DIR" build-host ;;
    shell) ensure_image; run bash ;;
    test) ensure_image; run make -C test ;;
    panel) ensure_image; mkdir -p ../../brain/ctrlr6/prophet-vs; podman run --rm --userns=keep-id -v "$PWD/../..":/repo:Z -w /repo/limbs/prophet "$IMAGE" make -C test panel ;;
    release|debug)
        ensure_image
        # the VS's ROM waves as the Evolver has them (its shapes 1-96), unless roms/ has a VS ROM
        evo=../evolver/src/RomWaveshapes.cpp
        if [ -f "$evo" ] && { [ ! -f roms/VS-WAVES.DAT ] || [ "$evo" -nt roms/VS-WAVES.DAT ]; }; then
            python3 tools/evolver_waves.py "$evo" roms/VS-WAVES.DAT
        fi
        type=Release; [ "${1:-release}" = debug ] && type=Debug
        run bash -c "cmake -S . -B $BUILD_DIR -G Ninja -DCMAKE_BUILD_TYPE=$type -DPROPHET_BOARD=${PROPHET_BOARD:-waveshare_lcd28} && cmake --build $BUILD_DIR"
        echo "-> $BUILD_DIR/prophet.uf2"
        ;;
    *) sed -n '2,9p' "$0"; exit 1 ;;
esac
