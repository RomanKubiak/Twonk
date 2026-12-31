# openfilter: the OPENFILTER, sixteen bands that can move

[![Listen: OPENFILTER, 303 Vowel](../../manual/sounds/fx-openfilter.avif)](../../manual/sounds/fx-openfilter.webm)

An equalizer worked with a finger on its curve, each band of which can move with the music. After
[OpenFilter](https://github.com/asantamarian/openfilter) 0.1.2 (AGPL-3.0-or-later, and so is this cell): its engine as it stands, with a panel,
a picture and presets of Twonk's.

| Part | Where |
|---|---|
| The engine | [brain/src/MIXER/OPENFILTER/upstream/dsp](../../../brain/src/MIXER/OPENFILTER/upstream/dsp/Engine.h); what is changed in it: [VERSION.txt](../../../brain/src/MIXER/OPENFILTER/upstream/VERSION.txt) |
| The cell: the values, the sidechain | [brain/src/MIXER/OPENFILTER/main.cpp](../../../brain/src/MIXER/OPENFILTER/main.cpp) |
| The curve and the spectrum | [brain/src/MIXER/OPENFILTER/Picture.hpp](../../../brain/src/MIXER/OPENFILTER/Picture.hpp) |
| The panel: rack strip and full view | [brain/src/MIXER/OPENFILTER/panel.lua](../../../brain/src/MIXER/OPENFILTER/panel.lua) |
| 26 presets | [presets.py](../../../brain/src/MIXER/OPENFILTER/presets.py), in hertz and milliseconds, writes `presets.txt` |
| The test | [brain/test/test_openfilter.cpp](../../../brain/test/test_openfilter.cpp) (`make run-test_openfilter`); the finger on the curve is in `test_cellui` |
| Licence, where it comes from | [brain/src/MIXER/OPENFILTER/README.md](../../../brain/src/MIXER/OPENFILTER/README.md) |

```
in -> LOOKAHEAD -> the bands of STEREO, LEFT, RIGHT -> those of MID, SIDE -> SPECTRAL bands -> OUTPUT, AUTO LEVEL, BALANCE -> out
   -> each moving band's detector (or the sidechain's sound)
```

## Values

`b1.` to `b16.` before a band's:

| Value | What it does |
|---|---|
| `on` | FREE, ON, OFF. A free band costs nothing |
| `freq` | 0 to 1 is 20 Hz to 20 kHz, by octaves: `20 * 1000^v` |
| `gain` | -30 to 30 dB. A bell or shelf at 0 dB that does not move costs nothing |
| `q` | 0 to 1 is 0.1 to 40, by ratios |
| `shape` | 0 bell, 1 low shelf, 2 high shelf, 3 low cut, 4 high cut, 5 notch, 6 band pass, 7 tilt shelf, 8 flat tilt, 9 all pass |
| `slope` | 6, 12, 18, 24, 30, 36, 48, 72, 96 dB per octave, and a wall for the cuts |
| `place` | STEREO, LEFT, RIGHT, MID, SIDE |
| `dynamic` | STILL, DYNAMIC (the band's gain moves), SPECTRAL (a gain for each bin of a transform). Bells, shelves and the tilt shelf only |
| `range` | how far it moves, -30 to 30 dB |
| `threshold`, `auto` | dBFS; with AUTO, -30 to +30 dB from the average; SPECTRAL by RESONANCE, 0 to 24 dB over the octave round it |
| `ratio`, `knee`, `attack`, `release` | 1 to 100, 0 to 24 dB, 0.05 to 500 ms, 5 ms to 5 s; ratio and times 0 to 1, by ratios |
| `trigger`, `key`, `mode` | ABOVE or BELOW; its OWN sound or the SIDECHAIN; SPECTRAL by LEVEL or RESONANCE |

For the unit: `scale` (every gain and range, -200 to 200 %), `output`, `balance`, `quality`, `length`, `lookahead`, `level` (AUTO LEVEL), `invert`, `delta`,
`listen` (0, or the band heard alone), `band` (the one in hand on the panel). Frequencies, gains, Qs, the first three of these and the first
thirteen bands' `on` can be modulated; what changes the delay cannot.

## QUALITY and its delay

| QUALITY | What it is | Delay at 48 kHz |
|---|---|---|
| ZERO DELAY | filters matched to the analog curve; in the top octave they leave it, a narrow band there by a dB or two | none |
| NATURAL | the same at four times the rate | 76 samples, 1.6 ms |
| LINEAR | one long convolution, the phase untouched | LOW 53 ms, MEDIUM 96 ms, more above |
| a SPECTRAL band | adds a transform of 2048 | 43 ms |
| LOOKAHEAD | | 2, 5, 10 ms |

The panel shows the delay and the load as they are (meters `delay` and `load`, in ms and in percent of a block's time).

## The picture

The curve is worked out from the coefficients that the filters have in the QUALITY that is set, so what is drawn is what is heard; the test holds the
two against each other for each shape in each QUALITY, to a quarter of a dB. It includes what the dynamics add at the moment. SPECTRAL bands stand still in it: only
the bar at the band moves, by the strongest of its bins. The spectrum is one transform of 4096, before and after as its real and imaginary part, left and right in turns, 25 times a second,
tilted by 3 dB an octave.

All of it is made between two blocks (`Processor::after`), three bands at a time, and only while the panel asks for the traces (`Trace::asked`, ABI 22).

| Trace | What |
|---|---|
| 1, 2 | the whole curve, or left's and right's where they differ (meter `split`, bit 0) |
| 3, 4 | middle's and side's (bit 1) |
| 5 | the spectrum: 256 points before, 256 after |
| 6 | the band in hand: 256 as it is set, 256 at the end of its RANGE |

## Beside the original

| OpenFilter | Here |
|---|---|
| 32 bands | 16 |
| left and right filtered one after the other | both in one loop, the same to the last bit, 40 % less time for the filters |
| tube and iron saturation (8 % of a core) | left out: DRIVE, OPENRIG and PULTEQ do that |
| Mixed phase, a detector with a filter of its own, spectral resolution | left out of the panel; the engine has them |
| EQ match, spectrogram, linking of instances | not there |

## Cost

On the brain's Pi 4, of one core, at 256 samples and 48 kHz:

| | |
|---|---|
| nothing on | 0.8 % |
| 8 bands, 16 bands | 1.6 %, 2.2 % |
| 8 moving | 2.3 % |
| 8 in NATURAL | 6.7 % |
| 8 in LINEAR, MEDIUM; MAX | 5.5 %; 20 % |
| 4 SPECTRAL | 11 %, in bursts every second block |
| the picture, while it is looked at | 2 % more |

It keeps 95 MB in memory, most of it LINEAR's longest kernels.
