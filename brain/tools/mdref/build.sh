#!/usr/bin/env bash
# Fetches the Machinedrum emulator at the commit this was written against and builds mdref for this PC.
# Everything lands in ~/.cache/twonk-mdref (MDREF_WORK): thousands of small files, too slow on the share.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
work="${MDREF_WORK:-$HOME/.cache/twonk-mdref}"
mkdir -p "$work"
get() { # repository commit folder
    local to="$work/$3" file
    [ -e "$to/.fetched" ] && return
    file="$work/$(basename "$1").tgz"
    for try in 1 2 3 4 5; do
        curl -sSfL -o "$file" "https://codeload.github.com/$1/tar.gz/$2" && gzip -t "$file" && break
        [ "$try" = 5 ] && { echo "could not fetch $1" >&2; exit 1; }
    done
    mkdir -p "$to"
    tar xzf "$file" --strip-components=1 -C "$to"
    rm "$file"
    touch "$to/.fetched"
}
get joelanders/gearmulator-md-mm 2d661110 src
get joelanders/dsp56300-md-mm 8902591c369f1a3d9da1e2829167a849bad52f31 src/source/cpu/dsp56300
get dsp56300/asmjit 3577608cab0bc509f856ebf6e41b2f9d9f71acc4 src/source/cpu/dsp56300/source/asmjit
get joelanders/mc68k-md-mm 83bd818e src/source/cpu/mc68k
cp "$here/CMakeLists.txt" "$here/mdref.cpp" "$work/"
podman run --rm --userns=keep-id -v "$work":/w:Z -w /w localhost/twonk-core-build:latest bash -c \
    "cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release > cmake.log 2>&1 && cmake --build build --target mdref | tail -1"
echo "$work/build/mdref"
