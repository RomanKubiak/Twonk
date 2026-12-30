# pulteq: the PULTEQ, a Pultec's equalizer

[![Listen: PULTEQ, The Low Trick](../../manual/sounds/fx-pulteq.avif)](../../manual/sounds/fx-pulteq.webm)

The tube program equalizer of the fifties, EQP-1A: broad curves, and lows that can be boosted and cut at the same place at once. After
[Pult-EQ](https://github.com/consint/Pult-EQ) by consint (GPL-3.0, and so is this cell): the unit's network, part by part, from a Faust program, and Airwindows' Tube2 behind it.

| Part | Where |
|---|---|
| The network | [brain/src/MIXER/PULTEQ/pultec.dsp](../../../brain/src/MIXER/PULTEQ/pultec.dsp), made into `Pultec.hpp` by `faust.sh` |
| The sound: gliding, the tube, the curve | [brain/src/MIXER/PULTEQ/Engine.hpp](../../../brain/src/MIXER/PULTEQ/Engine.hpp) |
| The cell | [brain/src/MIXER/PULTEQ/main.cpp](../../../brain/src/MIXER/PULTEQ/main.cpp) |
| The panel: rack strip and full view | [brain/src/MIXER/PULTEQ/panel.lua](../../../brain/src/MIXER/PULTEQ/panel.lua) |
| 19 presets | [brain/src/MIXER/PULTEQ/presets.txt](../../../brain/src/MIXER/PULTEQ/presets.txt) |
| The test | [brain/test/test_pulteq.cpp](../../../brain/test/test_pulteq.cpp) (`make run-test_pulteq`) |
| Licence, where it comes from | [brain/src/MIXER/PULTEQ/README.md](../../../brain/src/MIXER/PULTEQ/README.md) |

```
INPUT -> (M/S) -> network, left or middle  -> (L/R) -> DRIVE: tube, 1, 2 or 4 times oversampled -> MIX -> OUTPUT
               -> network, right or side
```

## Values

| Value | What it does |
|---|---|
| `boostlow`, `attenlow` | 0 to 10: up to 10.8 dB more, 9.8 dB less, below the frequency of `low` |
| `low` | 20, 30, 60, 100 Hz |
| `boosthigh`, `bandwidth`, `high` | up to 10.8 dB more round 3, 4, 5, 6, 10, 12 or 16 kHz; BANDWIDTH makes it broader and lower |
| `attenhigh`, `cut` | highs off, from 20, 10 or 5 kHz. It takes up to 3 dB of everything with it, as the unit does |
| `s.` before any of those | the same for the side, with `eq` at MID/SIDE; the ones without are then the middle's |
| `eq` | OUT, STEREO, MID/SIDE |
| `drive` | the tube, in ten steps; 0 is none. Its level is made up for |
| `sampling` | 1X, 2X, 4X: the tube's oversampling |
| `input`, `mix`, `output` | as everywhere |

BOOST and ATTEN at the same `low` do not cancel: the boost's shelf is lower than the cut's. With both at 10 and 30 Hz, 40 Hz is up 8.5 dB and 1 kHz down
6.9.

## Beside the original

| Pult-EQ | Here |
|---|---|
| the 16 kHz switch rings at 9.4 kHz, under the 10 kHz one: its capacitor is 15 nF | 5.2 nF, which with the same coil is 16 kHz |
| values in whole steps | they glide; a switch goes over in 10 ms, a change of DRIVE or of M/S through a short fade |
| up to 16 times oversampling | up to 4 |
| no picture of the curve | drawn from the network's own states |

The network is computed at the brain's rate. Against the same at 192 kHz it is right to 0.5 dB up to 10 kHz; a full boost at 3 kHz with no BANDWIDTH falls off sooner above that, by 2 dB at 16 kHz.

## Cost

On the brain's Pi 4, of one core, at 128 samples: 0.6 % with the tube off, with it 1.7 % at 1X, 2.7 % at 2X, 4.6 % at 4X.
