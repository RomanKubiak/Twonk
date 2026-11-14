#!/usr/bin/env bash
# Build the Evolver simulation.
#   ./build.sh            host tests (no board needed)
#   ./build.sh firmware   Teensy 4.1 firmware through PlatformIO
#   ./build.sh upload     build and flash an attached Teensy
#   ./build.sh clean      remove build outputs
set -euo pipefail

cd "$(dirname "$0")"

case "${1:-test}" in
    test)     make -C test ;;
    firmware) pio run ;;
    upload)   pio run -t upload ;;
    clean)    make -C test clean; rm -rf .pio ;;
    *)        sed -n '2,6p' "$0"; exit 1 ;;
esac
