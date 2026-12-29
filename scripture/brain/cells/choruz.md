# choruz: the CHORUZ, a chorus that moves as you play

[![Listen: CHORUZ, Talking Flanger](../../manual/sounds/fx-choruz.avif)](../../manual/sounds/fx-choruz.webm)

A chorus, ensemble and flanger whose speed, depth, feedback and mix are pulled along by how loud and how high you play, over cables
you plug in on the panel. After [Choruz](https://github.com/GreasyCratez/Choruz) by GreasyCratez (MIT), itself after a well-known pedal
with automatic modulation. The trackers, delay windows and curves are Choruz's, the code is written anew for the brain; the licence
stands in the engine's head.

| Part | Where |
|---|---|
| The engine | [brain/src/MIXER/CHORUZ/Choruz.hpp](../../../brain/src/MIXER/CHORUZ/Choruz.hpp) |
| The cell: values, words, the pictures' data | [brain/src/MIXER/CHORUZ/main.cpp](../../../brain/src/MIXER/CHORUZ/main.cpp) |
| The panel: rack strip and full view | [brain/src/MIXER/CHORUZ/panel.lua](../../../brain/src/MIXER/CHORUZ/panel.lua) |
| 23 presets, twelve of them after Choruz's programs | [brain/src/MIXER/CHORUZ/presets.txt](../../../brain/src/MIXER/CHORUZ/presets.txt) |
| The tests | [brain/test/test_choruz.cpp](../../../brain/test/test_choruz.cpp) (`make run-test_choruz`); the patch bay's in `test_cellui.cpp` |

```
in + feedback -> delay: 1 voice, or 3 a third of a turn apart -> BLEND, MIX -> OUTPUT
                   |        ^ LFO: RATE, SHAPE, DEPTH, WIDTH
                   +-> 6 kHz low-pass -> DC block -> knee -> FEEDBACK
key (the sound, or the sidechain) -> loudness -> DYN              } -> cables -> MIX, RATE, DEPTH, FEEDBACK
                                  -> its note, its brightness -> PITCH }
```

## Values

| Value | What it does |
|---|---|
| ALGORITHM | CHORUS: one voice, 16 ms, 9 either way. ENSEMBLE: three voices, 20 ms, 10 either way. FLANGER: 3.15 ms, 2.85 either way |
| SHAPE | the LFO: SAW, SINE, RAMP |
| RATE | 0.05 Hz to 819 Hz, 2 Hz in the middle; STILL at the end: DEPTH then sets where the delay stands. With SYNC a cycle's length, 8/1 to 1/32 |
| DEPTH, FEEDBACK | how much of the window the LFO uses; how much goes round again. At the end it sustains, and the knee holds it under 0.5 |
| WIDTH | how far the right side's LFO is ahead, 0 to 90 degrees |
| BLEND, MIX | MIX fades from dry to wet at equal power. INTO: the dry stays, MIX is what goes into the delay, so echoes ring on. WET: the wet alone |
| cables, and their amounts | none, DYN or PITCH into each of MIX, RATE, DEPTH, FEEDBACK; -100 to +100 |
| CABLES MODE | SUM: knob + CV x amount. ALT: from what the amount says (no CV) to the knob (full CV). EXT: an LFO of its own (EXT RATE) moves the knob; with a positive amount while the CV is up, with a negative one while it is down |
| THRESHOLD, SENSE | what DYN starts at; the level that is its top. The scale is the 36 dB under SENSE |
| DYN IS | FAST: the loudness over the threshold. RISE: climbs as long as it is over. GATE: all or nothing |
| RELEASE | the middle: it FOLLOWS. Left: falls by itself, 1.5 s to 30 ms. Right: holds, 50 ms to for ever |
| PITCH IS, AIM | NOTE: AIM in the middle is CENTRE alone; further out up to six semitones round it, then the further up (left: down) the more, then all of that side. TONE: brighter than BRIGHT (left: darker), AIM is how steeply. V/OCT: 5 V are all of it, AIM the volts an octave, 0.2, 1 or 6 |
| RAMP | the time PITCH takes to get there, up to 1.5 s |
| WANDER, BIT ROT, STARVE, HUM, SHORT | the circuit bent: a drifting clock, runs of samples upside down, fewer bits, 50 Hz in the delay, DYN leaking into all four knobs |

SET LEVEL and SET NOTE (SET BRIGHT with TONE) are the panel's: it reads the meters `peak`, `note` and `highs` and sets SENSE, CENTRE or
BRIGHT from what was just played.

## Beside the original

| Choruz | Here |
|---|---|
| knobs in MIDI's 0 to 127 | 0 to 1 and the like, as every cell's |
| Sync scales the rate to the tempo | the LFO is held to the beat: the same bar sounds the same each time. After a jump it drifts back within a tenth of a second, without a click. A cable into RATE goes through the lengths |
| the algorithm switches at once | the delay glides over, 20 ms |
| EXT ducks by DYN left of the middle and gates by PITCH right of it | by whichever cable is in |
| listens to its own input | or to the sidechain |
| Set Input Level, Set Center Pitch: hold, play, let go | a tap after playing |
| Track Tempo, the ON switch, LEAK, WORD, MIDI | left out: SYNC, the rack's own switch, FEEDBACK, STARVE; values are reached by [routes](../modulation.md) |

The note is found by YIN's difference function on an 8 kHz copy, 60 Hz to 1.1 kHz, every 10 ms, the search spread over the blocks. It hears one
note at a time: a chord gives PITCH nothing steady.
