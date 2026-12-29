# Bluetooth controllers

Game pads, joysticks and small VR remotes as sources on the MOD page and in the VJ page's routes.

## Pairing

CONFIG > CONTROL > BLUETOOTH: put the controller in pairing mode, SCAN, PAIR. It is trusted from then
on, so it connects by itself when it is switched on. The list shows what looks like a controller;
SHOW ALL DEVICES has the rest with a name (some remotes do not say what they are). A search stops
after a minute, or when the page is left. FORGET is tapped twice. Headphones are paired here too: [headphones.md](headphones.md).

`Bluetooth` talks to BlueZ over D-Bus (libdbus) on its own thread. Its pairing agent answers only for
the device being paired from here; BLE MIDI and its agent are the `twonk-blemidi` service's.

## What they give

`BtPads` (thread `bt-pads`) reads every kernel input node that came over Bluetooth. A controller is
often several (pad, motion sensors, touchpad), put together by its address. All values are 0 to 1:

| Control | Value |
|---|---|
| sticks | 0.5 in the middle (a 6% dead zone), right and up towards 1 |
| triggers | 0 let go, 1 pulled |
| D-pad | X and Y: 0, 0.5, 1 |
| buttons | 0 or 1; keys a remote claims are listed once pressed |
| TILT X Y Z | the accelerometer: 0.5 level, 0 and 1 a g either way |
| TURN X Y Z | the gyroscope: 0.5 still, 0 and 1 a turn a second |
| MOVE X Y | a remote that sends like a mouse: where it has been moved to |

A source's key is `sig:pad.<name>.<control>`; a second controller of the same make is `-2`. A route
from one that is not connected waits, and says NOT CONNECTED. A game pad's nodes are taken for
Twonk alone, so its touchpad does not move the screen's pointer.

## What works

Whatever Linux has as an input device: PlayStation, Xbox, Switch (Joy-Con too), 8BitDo, generic pads,
VR-Box style remotes. Not the hand controllers of the big VR headsets: Quest and Index ones do not
speak standard Bluetooth, and Gear VR and Daydream remotes use services of their own that would each need a driver.

`TWONK_PAD_DEMO=1 ./build.sh screenshot --view settings --settings-tab 2` draws the page with made-up
devices. Test: `test_pads`.
