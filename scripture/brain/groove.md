# GROOVE: dynamics over a drum track's steps

Each DRUMS track (sampler, drum synth, MIDI) has a GROOVE: accents, shorter and darker soft hits, a
moving time and a player's unevenness, put on the steps as they are played. The steps stay as they were
set, so a pattern of 16 equal hats stays that, and AMOUNT at 0 (or the preset OFF, the start) plays it so.

| Part | Where |
|---|---|
| The presets and what they do to a step | [Groove.hpp](../../brain/src/DRUMS/Groove.hpp), [Groove.cpp](../../brain/src/DRUMS/Groove.cpp) |
| A step as it plays (`Track::playing`), the make-up gain (`Track::grooveGain`) | [Track.cpp](../../brain/src/DRUMS/Track.cpp) |
| The box on a track's page | `SequencerView::drawGroove`, [SequencerView.cpp](../../brain/src/DRUMS/SequencerView.cpp) |
| Tests | [test_groove.cpp](../../brain/test/test_groove.cpp) |

## The box

Tap a track's hexagon for its page. The steps' hexagons on every DRUMS page are as strong as they will play.

| Control | What it does |
|---|---|
| the long button | the presets, by instrument. A preset brings its SWING, unless SWING was set by hand |
| AMOUNT | how much of everything here, to 150 % |
| LEVEL, DECAY, TONE, TIME | how far the preset moves each; DECAY and TONE also the other way round |
| HUMANIZE | unevenness of all four |
| LOOP | after how long the unevenness repeats: 1, 2 or 4 bars, or NEVER |
| DICE | another unevenness |
| MAKE-UP | the track's strip raised by what the accents took from the steps that are on (6 dB at most), as accents can only be made by lowering the rest. Not for a MIDI track's notes |
| SWING | every second step late: 50 % straight, 66 % a triplet. Works with GROOVE off |

The bars are the steps as they play: height the level, width the decay, place the time.

## How

A hit's level is the step's own times the groove's; decay, cutoff and time are added to the step's own.
The whole is kept in what a step can have: level never below a twentieth of the step's, time within half
a step with SWING and the step's own nudge.

TONE moves the cutoff, so a sampler track needs its FILTER on for it. A MIDI track takes the level as
velocity, the decay as gate and the tone as controller 74.

The unevenness is worked out from the dice, the place in the loop and nothing else: what the screen shows
is what is heard, and a pattern started again is played the same.

The curves are in sixteenths. On a 1/8 or 1/4 track a step takes the sixteenth it falls on (BACKBEAT on
quarters accents 2 and 4); the second of two 1/32s is softer; triplet tracks go along the curve a step at
a time.

## A new preset

A row at the **end** of the table in Groove.cpp (a session keeps the number): name, group, swing, then a
digit a sixteenth for the level (9 full, 0 a tenth), the decay (5 none, 12 % a digit) and the time (5 on
the grid, 4 % of a sixteenth a digit). Each string repeats by itself.
