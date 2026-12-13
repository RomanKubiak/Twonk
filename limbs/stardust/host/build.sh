#!/usr/bin/env bash
# Cross-compile StardustHost.exe (32-bit Windows) on Linux with clang-cl.
#
#   ./build.sh setup     install xwin and download the x86 MSVC CRT + Windows SDK
#   ./build.sh           configure and build (Release)
#   ./build.sh debug     configure and build (Debug)
#   ./build.sh clean     remove the build directory
#
# Tools, the sysroot, downloaded dependencies and the build live in
# $STARDUST_HOST_TOOLS (default /data/devel/stardust-host), not in the repo.
# Needs clang-cl, lld-link, llvm-rc, llvm-mt (Debian: clang-21 lld-21 llvm-21),
# cmake >= 3.22, ninja, cargo (for setup).
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
tools="${STARDUST_HOST_TOOLS:-/data/devel/stardust-host}"
sysroot="$tools/sysroot"
xwin="$tools/cargo/bin/xwin"

setup() {
    mkdir -p "$tools"
    if [ ! -x "$xwin" ]; then
        CARGO_HOME="$tools/cargo" CARGO_TARGET_DIR="$tools/cargo-target" cargo install --locked xwin
        rm -rf "$tools/cargo-target"
    fi
    if [ ! -d "$sysroot/crt/include" ]; then
        "$xwin" --accept-license --arch x86 --cache-dir "$tools/xwin-cache" splat --output "$sysroot"
        rm -rf "$tools/xwin-cache"
    fi
    echo "sysroot ready: $sysroot"
}

# JUCE asks for libraries with "#pragma comment (lib, "Dwrite.lib")" in mixed
# case; the SDK files are lower case and Linux file names are not. Link every
# name JUCE uses to the file that exists.
link_libs() {
    local lib name lower
    for lib in "$sysroot/sdk/lib/um/x86" "$sysroot/crt/lib/x86"; do
        grep -rhoE 'comment *\( *lib *, *"[A-Za-z0-9_]+(\.lib)?"' "$tools/deps/juce-src/modules" |
            sed -E 's/.*"([^"]+)"/\1/; /\.lib$/!s/$/.lib/' | sort -u |
            while read -r name; do
                lower="$(echo "$name" | tr 'A-Z' 'a-z')"
                if [ ! -e "$lib/$name" ] && [ -e "$lib/$lower" ]; then
                    ln -s "$lower" "$lib/$name"
                fi
            done
    done
}

build() {
    local config="$1" dir="$tools/build-$1"
    [ -d "$sysroot/crt/include" ] || setup
    cmake -S "$here" -B "$dir" -G Ninja \
        -DCMAKE_BUILD_TYPE="$config" \
        -DCMAKE_TOOLCHAIN_FILE="$here/cmake/win32-clang-cl.cmake" \
        -DXWIN_SYSROOT="$sysroot" \
        -DFETCHCONTENT_BASE_DIR="$tools/deps"
    link_libs
    cmake --build "$dir" --parallel
    local exe
    exe="$(find "$dir" -name StardustHost.exe -path '*artefacts*' | head -1)"
    mkdir -p "$tools/out"
    cp "$exe" "$tools/out/"
    file "$tools/out/StardustHost.exe" 2>/dev/null || true
    echo "built: $tools/out/StardustHost.exe"
}

case "${1:-release}" in
    setup)   setup ;;
    release) build Release ;;
    debug)   build Debug ;;
    clean)   rm -rf "$tools"/build-* "$tools/out" ;;
    *)       echo "usage: $0 [setup|release|debug|clean]" >&2; exit 2 ;;
esac
