#!/usr/bin/env bash
# Build groovecan for the Pi Zero 2 W inside the pinned podman image.
#   ./build.sh            cross build (aarch64)  -> build/aarch64/groovecan
#   ./build.sh host       native x86_64 build    -> build/host/groovecan (run on desktop)
#   ./build.sh debug      cross build, Debug
#   ./build.sh clean      remove build/
#   ./build.sh shell      interactive shell in the build container
#   ./build.sh image      (re)build the container image only
set -euo pipefail

cd "$(dirname "$0")"
IMAGE=groovecan-zero2w-build:latest

image() { podman build -t "$IMAGE" -f Containerfile .; }
ensure_image() { podman image exists "$IMAGE" || image; }
run() { local tty=; [ -t 0 ] && tty=-it; podman run --rm $tty --userns=keep-id -v "$PWD":/src:Z -w /src "$IMAGE" "$@"; }

cross() {
    ensure_image
    run bash -c "cmake -S . -B build/aarch64 -G Ninja -DCMAKE_BUILD_TYPE=$1 \
                    -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-aarch64.cmake \
                 && cmake --build build/aarch64 && file build/aarch64/groovecan"
}

case "${1:-release}" in
    image) image ;;
    clean) rm -rf build ;;
    shell) ensure_image; run bash ;;
    release) cross Release ;;
    debug) cross Debug ;;
    host)
        ensure_image
        run bash -c "cmake -S . -B build/host -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build/host"
        ;;
    *) sed -n '2,8p' "$0"; exit 1 ;;
esac
