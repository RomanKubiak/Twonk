#!/usr/bin/env bash
# Copy the cross-built binary to the Pi and optionally run it.
#   ./deploy.sh pi@groovecan.local          copy to ~/groovecan
#   ./deploy.sh pi@groovecan.local run      copy and run fullscreen (KMS/DRM, no desktop needed)
# One-time on the Pi:  sudo apt install libsdl2-2.0-0
set -euo pipefail

cd "$(dirname "$0")"
HOST=${1:?usage: $0 user@host [run]}
BIN=build/aarch64/groovecan
[ -f "$BIN" ] || { echo "no $BIN - run ./build.sh first" >&2; exit 1; }

scp "$BIN" "$HOST":groovecan
if [ "${2:-}" = run ]; then
    ssh -t "$HOST" './groovecan --fullscreen'
fi
