# endless: the ENDLESS, a sustainer for notes that stay

[![Listen: ENDLESS, Long Lead on a guitar](../../manual/sounds/fx-endless.avif)](../../manual/sounds/fx-endless.webm)

A guitar pedal's sustainer is a compressor: it lifts what is still there, and the note ends when the string goes
under the noise. ENDLESS has that, and behind it a second sustainer that does not need the string: it finds the
note's partials (a transform of 85 ms, 47 times a second) and keeps a sine for each. While the string sounds, a sine
only makes up for what the string has lost, in phase with it. When the string is gone the sines are the note.

| Part | Where |
|---|---|
| The engine | [brain/src/MIXER/ENDLESS/Endless.hpp](../../../brain/src/MIXER/ENDLESS/Endless.hpp) |
| The cell | [brain/src/MIXER/ENDLESS/main.cpp](../../../brain/src/MIXER/ENDLESS/main.cpp) |
| The panel: rack strip and full view | [brain/src/MIXER/ENDLESS/panel.lua](../../../brain/src/MIXER/ENDLESS/panel.lua) |
| 20 presets | [brain/src/MIXER/ENDLESS/presets.txt](../../../brain/src/MIXER/ENDLESS/presets.txt) |
| The test | [brain/test/test_endless.cpp](../../../brain/test/test_endless.cpp) (`make run-test_endless`) |

```
in --GATE--> (+) --> SUSTAIN --> HEAT --> TONE --> LEVEL --> MIX
 |            ^
 +-> partials +-- RING, with OCT DOWN and OCT UP, DRIFT, WIDTH
```

| Value | What it does |
|---|---|
| LENGTH | how long the note takes to fall by 60 dB: 1 s to 2 min, then ENDLESS |
| RING | how much of the held note there is; at 0 it is the pedal alone |
| BLOOM | how slowly the held note comes and goes, 12 ms to 3 s |
| NEW NOTES | SWAP: a new note lets the last one go. STACK: they pile up, 64 partials in all |
| HOLD | keeps what sounds now and takes nothing new, to play over |
| CLEAR | lets everything go |
| SENSE | the quietest partial it takes, -30 to -80 dB |
| DAMP | the high partials die sooner (not with LENGTH on ENDLESS) |
| DRIFT, WIDTH | the held partials wander in pitch and level; they spread left and right |
| SUSTAIN, ATTACK | the pedal: up to 54 dB of lift, and how much of the pick gets through |
| GATE | mutes the string's hiss under it. What is held stays |
| HEAT, TONE | an overdrive after the pedal; darker or brighter |

It holds notes with a pitch, chords too. Noise, picks and drums pass and are not held; a mix gives a drone of its
strongest notes. Control changes on the effect's MIDI line turn the values, the first with controller 20, HOLD with
26 ([cells.md](../cells.md), `midiKnobs`).
