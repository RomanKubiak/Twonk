# tuner: the TUNER insert

A tuner for a guitar or a bass, in any insert slot (see [cells.md](../cells.md)): the sound passes
untouched, to the bit and without delay, and the panel shows the string's note and how far off it is.

| Part | Where |
|---|---|
| The cell: values, texts, meters, MUTE | [brain/src/MIXER/TUNER/main.cpp](../../../brain/src/MIXER/TUNER/main.cpp) |
| The pitch: `tuner::Detector` | [brain/src/MIXER/TUNER/Detector.hpp](../../../brain/src/MIXER/TUNER/Detector.hpp), [Detector.cpp](../../../brain/src/MIXER/TUNER/Detector.cpp) |
| The panel, and the tunings' notes | [brain/src/MIXER/TUNER/panel.lua](../../../brain/src/MIXER/TUNER/panel.lua) |
| Tests | [test_tuner.cpp](../../../brain/test/test_tuner.cpp) (the detector, the cell), the panel in [test_cellui.cpp](../../../brain/test/test_cellui.cpp) |

| Value | Does |
|---|---|
| TUNING | CHROMATIC, STANDARD, HALF DOWN, FULL DOWN, DROP D, DROP C, OPEN G, OPEN D, OPEN E, DADGAD, 7 STRING, BASS 4, BASS 5 |
| STRING | AUTO: the string nearest to what is played. 1 (the thinnest) to 7: that one only, for a string far from its note |
| A4 | 415 to 466 Hz, what the notes are counted from |
| MUTE | nothing goes out; the tuner still hears |

The meters: `freq`, what it hears in Hz (0: no note), `clarity` (0 to 1) and `in`. The cell knows
nothing of notes: which one is meant, and the cents, are worked out in the panel.

**A new tuning** goes at the end of two lists, as sessions keep them by number: its name in `tunings` in
main.cpp, its strings as MIDI notes, the thickest first, in `tunings` in panel.lua.

## The panel

Drawn whole in Lua in GLITCH's pixels, colours and letters. The note is a picture that breaks up: the
further the string is off, the more its rows slip apart and the more streaks cross the screen. Within 3
cents it is whole, green and still.

- Cyan is flat, TUNE UP; pink is sharp, TUNE DOWN. On the right the cents, or semitones from 99.5 cents on.
- **The scale** is 50 cents each way. **The strobe** under it runs left when flat, right when sharp, and
  stands when the string is right.
- **The strings**: a tap keeps to that one (ONLY), another tap or AUTO lets go. A string in tune for
  about half a second is ticked off (OK), until the tuning or A4 changes or it is tapped. CHROMATIC shows the twelve notes.
- `<` `>` or a tap on its name change the tuning; `-` `+` move A4 by 1 Hz, a tap on it goes back to 440.
- When the string has died away its last reading stays, dimmed.

Its rack strip ([the rack strips](../cells.md#the-rack-strips)) has all of this but the strobe: the note, the cents, the scale, the strings, the
tuning, A4 and MUTE.

## How it hears

Left and right are added, filtered to 20 Hz to 1.8 kHz and brought down to about 12 kHz. Every 21 ms the last 120 ms
are compared with themselves shifted (the normalised square difference of McLeod's pitch method); the first
shift that fits nearly as well as the best is the period, so a string whose note is weaker than its
overtones is still read right. The period is measured again over as many repeats as fit. The median
of the last five readings is shown, eased. It takes one note at a time; a chord or noise mostly gives none.

On made-up plucked strings, from a bass's low B (30.9 Hz) to E6 (1319 Hz), at 44.1, 48 and 96 kHz: within 0.2
cents. A note is there about 150 ms after the pick. It reads from 27 to 1400 Hz, above about -66 dB.

The work of a reading is spread over the blocks until the next, and stops in silence.
