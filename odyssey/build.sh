#!/usr/bin/env bash
# Build the RP2350 odyssey firmware inside the pinned podman image.
#   ./build.sh            Release build -> build/odyssey.uf2
#   ./build.sh debug      Debug build
#   ./build.sh clean      remove build/
#   ./build.sh shell      interactive shell in the build container
#   ./build.sh image      (re)build the container image only
set -euo pipefail

cd "$(dirname "$0")"
IMAGE=groovecan-odyssey-build:latest
BUILD_DIR=build

image() { podman build -t "$IMAGE" -f Containerfile .; }
ensure_image() { podman image exists "$IMAGE" || image; }
run() { local tty=; [ -t 0 ] && tty=-it; podman run --rm $tty --userns=keep-id -v "$PWD":/src:Z -w /src "$IMAGE" "$@"; }

case "${1:-release}" in
    image) image ;;
    clean) rm -rf "$BUILD_DIR" ;;
    shell) ensure_image; run bash ;;
    release|debug)
        ensure_image
        type=Release; [ "${1:-release}" = debug ] && type=Debug
        run bash -c "cmake -S . -B $BUILD_DIR -G Ninja -DCMAKE_BUILD_TYPE=$type && cmake --build $BUILD_DIR"
        echo "-> $BUILD_DIR/odyssey.uf2"
        ;;
    *) sed -n '2,7p' "$0"; exit 1 ;;
esac
