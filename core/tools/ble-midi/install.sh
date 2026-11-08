#!/usr/bin/env bash
# Install the BLE MIDI peripheral bridge on the RPi3B. Run ON the Pi (or via the
# core's build.sh helper). Idempotent.
#
# Prerequisite: onboard Bluetooth must be enabled (no dtoverlay=disable-bt in
# /boot/firmware/config.txt) and `hci0` present - check with `bluetoothctl show`.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"

sudo apt-get install -y python3-dbus python3-rtmidi

sudo install -d /opt/groovecan-blemidi
sudo install -m 755 "$HERE/ble_midi_bridge.py" /opt/groovecan-blemidi/
sudo install -m 644 "$HERE/groovecan-blemidi.service" /etc/systemd/system/

sudo systemctl daemon-reload
sudo systemctl enable groovecan-blemidi
sudo systemctl restart groovecan-blemidi   # pick up a redeployed script
sleep 1
systemctl --no-pager --full status groovecan-blemidi | head -10
