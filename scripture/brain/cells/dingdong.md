# dingdong: the DING DONG, a passive diode ring

[![Listen: DING DONG, Church Bells on electric piano](../../manual/sounds/fx-dingdong.avif)](../../manual/sounds/fx-dingdong.webm)

The ring modulator of the project `../../dingdong` (`DESIGN.md`): two OEP A262A6E transformers, four germanium diodes, a null trimmer and
nothing else. On the board the carrier is a jack; here the cell also has an oscillator for it.

| Part | Where |
|---|---|
| The circuit | [brain/src/MIXER/DINGDONG/Ring.hpp](../../../brain/src/MIXER/DINGDONG/Ring.hpp) |
| The cell: values, oscillator, notes, MIX, meters, traces | [brain/src/MIXER/DINGDONG/main.cpp](../../../brain/src/MIXER/DINGDONG/main.cpp) |
| The panel: rack strip and full view | [brain/src/MIXER/DINGDONG/panel.lua](../../../brain/src/MIXER/DINGDONG/panel.lua) |
| 17 presets | [brain/src/MIXER/DINGDONG/presets.txt](../../../brain/src/MIXER/DINGDONG/presets.txt) |
| The test | [brain/test/test_dingdong.cpp](../../../brain/test/test_dingdong.cpp) (`make run-test_dingdong`) |

```
in -> SIGNAL -> T1 -> four diodes -> T2 -> GAIN -> MIX, OUTPUT
                ^ centre taps, NULL ^
OSC, the note or the sidechain -> CARRIER
```

## Values

| Value | What it does |
|---|---|
| SIGNAL, CARRIER | the levels into the two inputs, in the board's volts |
| SOURCE | OSC: FREQ, 20 Hz to 8 kHz. NOTE: the last note of the track's MIDI, INTERVAL semitones away, with bend and GLIDE. SIDECHAIN: the track patched on [ROUTING](../routing.md) |
| WAVE, SPREAD | SINE, TRIANGLE, SAW, SQUARE; the two sides up to an octave apart, half each way |
| DIODES | 1N34A as built, BAT46, 1N4148 |
| MISMATCH | how far the four diodes are from alike. 0 to 1; at 1 as in the project's simulation |
| NULL | the trimmer between the centre taps |
| GAIN | the level behind T2: a passive ring loses most of it |
| MIX, OUTPUT | not on the board |

## Against ngspice

The project's `sim.py` ran the same ring in ngspice. The signal is 440 Hz, the carrier 2 kHz; one sideband across R5, in mV:

| Signal, carrier (V pp) | ngspice | Here |
|---|---|---|
| 0.3, 1 | 44.6 | 44.8 |
| 0.3, 2 | 52.9 | 53.0 |
| 0.9, 2 | 155.7 | 156.1 |
| carrier's leak, diodes apart, trimmer in the middle | 6.4 | 5.4 |
| the same, trimmed to either side | 39.4, 26.5 | 38.4, 27.7 |

`test_dingdong` holds the sidebands to within 1.5 %.

## Cost

Each sample solves the three loop currents by Newton's method, at twice the rate. About 9.5 % of a core of the Raspberry Pi 4 in stereo.
