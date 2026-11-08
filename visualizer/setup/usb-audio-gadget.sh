#!/usr/bin/env bash
# OPTIONAL cable-only feed: make the Pi Zero a USB audio (UAC2) gadget so the 3B,
# as USB host, plays its mix over the single USB cable and the Zero captures it -
# no extra sound card. Needs "dtoverlay=dwc2" in config.txt (see config.txt.append).
#
# Reliability note: the gadget audio loopback is the finicky part of this project.
# If it fights you, use the rock-solid alternative instead: a cheap USB audio
# dongle plugged into the Zero, fed from the mixer's / 3B's analog line-out. Then
# you do NOT need this script or dwc2 at all - glslViewer --audio just sees the
# dongle's capture device.
#
# Run once at boot (e.g. from rc.local or a systemd oneshot BEFORE the visualizer).
set -euo pipefail

modprobe libcomposite
cd /sys/kernel/config/usb_gadget/
mkdir -p groovecan && cd groovecan

echo 0x1d6b > idVendor          # Linux Foundation
echo 0x0104 > idProduct         # Multifunction Composite Gadget
echo 0x0100 > bcdDevice
echo 0x0200 > bcdUSB

mkdir -p strings/0x409
echo "groovecan"         > strings/0x409/manufacturer
echo "groovecan visuals" > strings/0x409/product

mkdir -p configs/c.1/strings/0x409
echo "audio" > configs/c.1/strings/0x409/configuration
echo 250     > configs/c.1/MaxPower

# UAC2 function. The host (3B) plays to the gadget; on the Zero this stream shows
# up as an ALSA CAPTURE device that glslViewer --audio reads.
mkdir -p functions/uac2.usb0
echo 48000 > functions/uac2.usb0/p_srate   # host->gadget playback rate
echo 2     > functions/uac2.usb0/p_chmask  # stereo

ln -s functions/uac2.usb0 configs/c.1/

# bind to the first UDC
ls /sys/class/udc | head -n1 > UDC

echo "UAC2 gadget bound. On the 3B: aplay -l should show a new USB card; route the"
echo "groovecan mix to it. On the Zero: arecord -l shows the capture device for --audio."
