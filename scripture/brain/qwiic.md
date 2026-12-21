# The small I2C boards

`QwiicDevices` (thread `i2c-qwiic`) looks for both every two seconds, so they can be plugged in or
out while the app runs. A lost transfer is tried again; a board counts as gone after a second or
more of them.

## The alphanumeric display (0x70)

Four 14-segment characters go round the CPU load (`C23%`), the CPU temperature (`61°C`) and the
memory in use (`M34%`), two seconds each. The segments' wiring to the VK16K33's memory is in
`QwiicDevices::segments`. (The chip answers a read of several bytes with some left out: check its
memory a byte at a time.)

## The thermal camera (0x69)

An 8×8 picture in quarter degrees, ten a second, read only while it is shown or played.

- **DRONE page**: a small preview at the top right of DRONE, SWARMATRON and PARTIALS, with the
  warmest spot's temperature. A tap turns it a quarter; after four it is mirrored too (eight ways,
  kept in `prefs.conf` as `thermal.way`). It is left out where it would cover the controls.
- **PARTIALS > LEVELS: THERMAL** (`partials.1.source`): each pixel sets a partial's level. The bottom
  row is partials 1 to 8 from left to right, the top row 57 to 64; those past 64 are silent. FEEDBACK
  is how far the picture counts, as with the video; choosing THERMAL with FEEDBACK down turns it up.
  The big picture has each pixel's partial number.

`ThermalPartials` makes the levels: the room is the picture's lower quarter, within 0.75 °C of it is
silent and at least 4 °C above it is full. So with nothing warm in view PARTIALS is silent, and a
hand plays the partials it covers. Without a camera the partials play as set.

`TWONK_THERMAL_DEMO=1 ./build.sh screenshot --view drone` draws a made-up picture. Test: `test_thermal`.
