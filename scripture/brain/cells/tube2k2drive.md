# tube2k2drive: the 2K2DRIVE, one pentode pushed

[![Listen: 2K2DRIVE, Crunch](../../manual/sounds/fx-tube2k2drive.avif)](../../manual/sounds/fx-tube2k2drive.webm)

The overdrive of the project `../../2k2drive` (`2k2drive_design.md`): two op-amp stages on a single 12 V, three vactrols that open the
second, a Soviet 2K2M pentode at 150 V, a two-knob tone stack. A circuit simulation with the board's values; the tube's plate current is
the one of the [2K2M](tube2k2m.md) compressor.

| Part | Where |
|---|---|
| The circuit | [brain/src/MIXER/TUBE2K2DRIVE/Drive2k2.hpp](../../../brain/src/MIXER/TUBE2K2DRIVE/Drive2k2.hpp) |
| The cell: values, follower, MIX, meters, traces | [brain/src/MIXER/TUBE2K2DRIVE/main.cpp](../../../brain/src/MIXER/TUBE2K2DRIVE/main.cpp) |
| The panel: rack strip and full view | [brain/src/MIXER/TUBE2K2DRIVE/panel.lua](../../../brain/src/MIXER/TUBE2K2DRIVE/panel.lua) |
| 16 presets | [brain/src/MIXER/TUBE2K2DRIVE/presets.txt](../../../brain/src/MIXER/TUBE2K2DRIVE/presets.txt) |
| The test | [brain/test/test_2k2drive.cpp](../../../brain/test/test_2k2drive.cpp) (`make run-test_2k2drive`) |

```
INPUT -> U1A x 5.7 -> U1B x 3 to 220 -> C16, R22 -> V1 (screen: R25, SCREEN, C17) -> C18, TREBLE, LOW -> GAIN -> U2A -> MIX, OUTPUT
                        ^ DRIVE, with the lit LDR beside it
                        +- LED <- CV + FOLLOW x loudness (the track, or the sidechain)
```

## Values

| Value | What it does |
|---|---|
| INPUT | -24 to 24 dB. At 0 full scale is 0.25 V, a guitar's |
| DRIVE | the 100 k pot, log and the other way round |
| CV | the jack, 0 to 5 V. Can be modulated |
| FOLLOW | adds a loudness follower to it. Not on the board |
| VACTROL | RED, GREEN, BLUE: about 2.5 k, 1.1 k and 4.8 k at 5 V, each with its own rise and fall |
| KEY | what FOLLOW hears: TRACK or the slot's sidechain |
| SCREEN | R26: 100 k, 220 k as built, 470 k |
| TREBLE, LOW, GAIN | the board's pots |
| STEREO | MONO runs one channel, on both sides |
| MIX, OUTPUT | not on the board. The dry sound waits for the oversampling, so the two add in step |

## What the simulation says about the board

With nothing playing the plate stands at 102 V, the screen at 45 V and the supply at 143 V, with 0.30 mA through the tube. The design note
expects about 0.7 mA, the screen at 50 to 60 V and the plate at 70 to 90 V. The curves come from the datasheet, not from a tube on the
bench: measure the screen first when the board is built, and take a smaller R25 if it sits low.

The sounds people will look for are all from the circuit: the op-amp clips one side before the other, the grid conducts and charges C16,
so the bias walks down and comes back in a tenth of a second, and the screen and the supply sag.

## Cost

Four times oversampled. About 7 % of a core of the Raspberry Pi 4 for a channel, so 14 % in STEREO.
