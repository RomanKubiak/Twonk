# delay: the DELAY, a digital delay with four taps

[![Listen: DELAY, Dub Echo](../../manual/sounds/fx-delay.avif)](../../manual/sounds/fx-delay.webm)

One line of 40 s, read at up to four places at once. Each tap has its own time, level, side, filter and way back into
the line. The times are in time with the core's clock or free. The code is written here. The usual set of a plug-in
delay (time, sync with dotted, triplet and quintuplet lengths, feedback, spread, modulation) was looked up in
[O-DigiDelay](https://github.com/taylorbrook/O-Audio-VST-Development/tree/main/plugins/O-DigiDelay) (AGPL-3.0); none
of its code is used.

| Part | Where |
|---|---|
| The engine: the line, the taps, the loop, the LFO, FREEZE | [brain/src/MIXER/DELAY/Delay.hpp](../../../brain/src/MIXER/DELAY/Delay.hpp) |
| The cell: its values, their words, the picture's data | [brain/src/MIXER/DELAY/main.cpp](../../../brain/src/MIXER/DELAY/main.cpp) |
| The panel: its rack strip and its full view | [brain/src/MIXER/DELAY/panel.lua](../../../brain/src/MIXER/DELAY/panel.lua) |
| 41 presets, for the effect list and the selector: the usual delays, then ones whose times and filters move | [brain/src/MIXER/DELAY/presets.txt](../../../brain/src/MIXER/DELAY/presets.txt) |
| The test: the real cell through CellHost | [brain/test/test_delay.cpp](../../../brain/test/test_delay.cpp) (`make run-test_delay`) |

In the effect list it is with the reverbs and the BBD.

```
 in --SEND--> (+) --> [ the line, 40 s ] --+--> tap 1 --filter--+--LEVEL, PAN--> (+) --DUCK--> MIX
               ^                           +--> tap 2 ...       |
               |                           +--> tap 4 ...       | FEED: how much of each goes round
               +-- limiter -- DRIVE -- LOW, HIGH CUT -- CROSS -- FEEDBACK
```

## The values

**Each tap (TAP 1 to 4)**

| Value | What it does |
|---|---|
| ON | the tap is there; off, it neither sounds nor goes round |
| TIME | SYNC: one of 31 lengths, 1/64 to 8 bars (D dotted, T triplet, Q quintuplet). FREE: 1 ms to 20 s |
| LEVEL, PAN | how loud it is (+3.9 dB at most) and on which side. They don't change what goes round |
| FEED | how much of it goes back into the line. When the taps' FEEDs add up to more than 100 %, they are scaled down to 100 % |
| FILTER, CUTOFF, RESO | OFF, LOW, BAND, HIGH, NOTCH, 12 dB an octave. The filter is inside the loop, so each repeat is filtered again |
| MOD | how much the LFO moves this tap's time; below zero, the other way |

**All of them**

| Value | What it does |
|---|---|
| SYNC, TIME | the taps' times by the tempo or free; TIME multiplies all four, x 1/4 to x 4 (in steps when synced) |
| CHANGE, GLIDE | a new time: TAPE slides there over GLIDE and bends the pitch; FADE crosses over in 30 ms with no bend |
| SEND | what goes into the line. At 0 the repeats go on and nothing new joins them: turn it up for one word or hit |
| FEEDBACK | 0 to 120 %. Past 100 % the repeats build up, and a limiter holds them |
| CROSS | what goes round changes sides. At 100 % the sound goes in at the left and each repeat is on the other side |
| LOW CUT, HIGH CUT, DRIVE | in the loop: each repeat is thinner, duller or more bent than the last |
| FREEZE | the line repeats what it holds, as far back as the longest tap, unchanged for as long as it is on. Nothing new gets in; the taps' filters and levels still work on it |
| LFO: SHAPE, SYNC, RATE, DEPTH, PHASE | sine, triangle, ramps, square, random, sample and hold, or wow (three sines, as a worn tape). Up to 50 ms either way. PHASE spreads the taps and the two sides over the cycle |
| LFO>CUT | the LFO on the taps' cutoffs, up to 4 octaves |
| CUTOFF, RESO (FILTERS) | shift all four filters together |
| SPREAD | the right side up to 30 ms later |
| DUCK | the repeats go down while something comes in |
| MIX | at 50 % both are at full level; at 0 the sound passes to the bit |

A synced time that would be longer than the line (8 bars below 48 BPM, or with TIME turned up) is halved until it fits.

## Its knobs over MIDI

The delay has a MIDI line of its own, FX 1 to FX 16, which MIX > ROUTING > MIDI and the sequencers list as "FX n
DELAY". A control change there, on any channel, turns one of its values over the whole range. The knob on the screen
moves with it. The display shows the controller of the knob touched last.

| Controller | Turns |
|---|---|
| 20 to 28 | tap 1: ON, TIME, LEVEL, PAN, FEED, FILTER, CUTOFF, RESO, MOD |
| 29 to 37, 38 to 46, 47 to 55 | taps 2, 3 and 4, in the same order |
| 56, 57, 58, 59 | SYNC, TIME, CHANGE, GLIDE |
| 60, 61, 62, 63 | SEND, FEEDBACK, CROSS, LOW CUT |
| 64 | FREEZE: a keyboard's sustain pedal |
| 65, 66 | HIGH CUT, DRIVE |
| 67, 68, 69, 70 | LFO: SHAPE, SYNC, RATE, DEPTH |
| 71 | RESO of all four: what a MIDI track's RESO steps send |
| 72, 73 | LFO>CUT, PHASE |
| 74 | CUTOFF of all four: what a MIDI track's CUT steps send |
| 75, 76, 77 | SPREAD, DUCK, MIX |

The rule is `cell::midiKnobs`, in [Abi.hpp](../../../brain/src/CELLS/cell/Abi.hpp): controller 20 + n turns value n.
Any insert can ask for it. The mod matrix reaches all 58 values as well, as it does for every cell's first 64.

## Notes

- A tap that stands still is read on whole samples, so a repeat is as bright as the sound that went in. Only a moving
  one is read between samples (a cubic).
- A bus or a group with a DELAY on it runs on for 45 s after it falls silent, not 2 s: a repeat may still be on its
  way (`restAfter` in [ChannelMixer.cpp](../../../brain/src/MIXER/ChannelMixer.cpp)).
- The line takes 17 MB of memory at 48 kHz.
- On the brain (Cortex-A72) one tap takes 1.4 % of a core, four with everything moving 3.6 % (measured 2026-12-29).
