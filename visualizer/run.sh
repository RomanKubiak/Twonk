#!/usr/bin/env bash
# Launch the groovecan visualizer with glslViewer on a Raspberry Pi Zero.
#
# Audio-reactive shaders need the 3B's audio arriving at THIS Pi as a capture
# device (see README: USB audio dongle on the Zero, or the USB-audio gadget).
# List capture devices with:  glslViewer --audio
# then set AUDIO_ID below to the one carrying the mix.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

SHADER="${1:-$HERE/shaders/rgbaxes.frag}"   # default: the ported M3BXzm
AUDIO_ID="${AUDIO_ID:-0}"                    # capture device id carrying the 3B mix

# Keep the pixel count low: the Zero's VideoCore IV is modest and composite blurs
# anything sharper anyway. Tune to your mode (PAL ~720x576i, NTSC ~720x480i).
W="${W:-360}"
H="${H:-288}"

OSC_PORT="${OSC_PORT:-8000}"   # listen for OSC uniforms from the 3B; set empty to disable

exec glslViewer "$SHADER" \
    --audio "$AUDIO_ID" \
    ${OSC_PORT:+-p "$OSC_PORT"} \
    -w "$W" -h "$H" \
    --fullscreen \
    --nocursor \
    --noncurses
    # The 3B's core streams these uniforms when GROOVECAN_OSC_TARGET=<this-host>:8000:
    #   u_hit (float)      any track firing -> decaying global flash
    #   u_trk0..u_trk7     per-track trigger envelopes
    #   u_bpm, u_play      tempo and transport state
    # A shader just declares the ones it wants, e.g.  uniform float u_hit;
