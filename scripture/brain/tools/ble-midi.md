# BLE MIDI peripheral — twonk RPi3B

Makes the Pi a **Bluetooth-LE MIDI peripheral**: it advertises the standard BLE-MIDI
GATT service as `twonk`, and other BLE devices (phones, tablets, laptops, BLE-MIDI
apps) **connect to it** and send/receive MIDI. Incoming MIDI is injected into the
core's ALSA input (`twonk in`); MIDI the core sends out (`twonk feedback`) is
forwarded back to the connected device.

This is the **server/peripheral** role — the connectable endpoint. Note most *hardware*
BLE-MIDI controllers (wireless keyboards/pads) are peripherals too and will not connect
to another peripheral; for those the Pi must be a **central** instead (see the bottom).

## Prerequisite: onboard Bluetooth enabled

The Pi 3B's onboard BT must be on — i.e. **no** active `dtoverlay=disable-bt` in
`/boot/firmware/config.txt` (re-enabling it needs a reboot and moves the serial console
to the mini-UART). Verify:

```bash
bluetoothctl show | grep -E 'Powered|Alias'   # want: Powered: yes
```

## Install

```bash
# on the Pi
brain/tools/ble-midi/install.sh
# or from the dev machine via the core helper:
cd core && ./build.sh deploy-blemidi twonk
```

It installs `python3-dbus` + `python3-rtmidi`, drops the bridge in
`/opt/twonk-blemidi/`, and enables `twonk-blemidi.service`.

## Connecting a device

The Pi advertises as **twonk**. From a central:

- **iOS/macOS:** a BLE-MIDI app, or macOS *Audio MIDI Setup → MIDI Studio → Bluetooth*,
  then connect to `twonk`.
- **Android:** an app such as "MIDI BLE Connect" / "MIDI+BTLE".
- Pairing is **just-works** (a NoInputNoOutput agent accepts automatically).

Once connected, the device's MIDI drives the same parameters the core's MIDI input
already handles (the CC bindings in `MidiControl.cpp`): notes play, CC 20+/30+ automate
the per-track synth tune/decay, etc.

Check the wiring on the Pi:

```bash
systemctl status twonk-blemidi          # service + "advertising" log line
aconnect -l                                 # BLE-MIDI <-> twonk seq ports
aseqdump -p 'BLE-MIDI:to synth'             # watch incoming MIDI live
```

The bridge auto-connects its ALSA ports to the core's every few seconds, so it
re-links if the core restarts. SysEx is not forwarded in this version.

## How it works

`ble_midi_bridge.py` registers, over the BlueZ D-Bus API:
- a **GATT service** `03B80E5A-…C700` with one characteristic `7772E5DB-…6BF3`
  (`read` / `write-without-response` / `notify`),
- an **LE advertisement** carrying that service UUID and the name `twonk`,
- a **just-works pairing agent**.

Inbound: `WriteValue` → strip BLE timestamps → raw MIDI → `python-rtmidi` virtual
port **`BLE-MIDI:to synth`** → `aconnect` → `twonk in`.
Outbound: `twonk feedback` → **`BLE-MIDI:from synth`** → encode with a BLE
timestamp → `notify`.

## Central-role variant (connect TO hardware controllers)

If instead you want the Pi to connect out to BLE-MIDI *controllers*, BlueZ has a native
MIDI plugin: set `Experimental = true` in `/etc/bluetooth/main.conf`, restart
`bluetooth`, then `bluetoothctl` scan/pair/connect the controller — BlueZ creates ALSA
seq ports for it automatically, which you `aconnect` to `twonk in`. That path needs
no custom code and can run alongside this peripheral.
