# tresonator: the T-RESONATOR insert

[![Listen: T-RESONATOR, Filters Talking](../../manual/sounds/fx-tresonator.avif)](../../manual/sounds/fx-tresonator.webm)

Two ladder filters and two delay lines, each fed by the others, in an insert slot (see
[cells.md](../cells.md)): filter, echo, flanger, resonating pipes, reverb, and an instrument of its own,
since most settings of it sound without any input.

It is after the Jomox T-Resonator, from its manual (signal flow, controls, the programs and their
ranges) and from the maker's own recordings. There is no schematic: what the manual does not say is
listed below, under "What is a guess".

| Part | Where |
|---|---|
| The cell: values, texts, meters | [brain/src/MIXER/TRESONATOR/main.cpp](../../../brain/src/MIXER/TRESONATOR/main.cpp) |
| The network: `tres::Resonator`, `tres::Ladder`, `tres::Line` | [brain/src/MIXER/TRESONATOR/Resonator.hpp](../../../brain/src/MIXER/TRESONATOR/Resonator.hpp), [Resonator.cpp](../../../brain/src/MIXER/TRESONATOR/Resonator.cpp) |
| The panel | [brain/src/MIXER/TRESONATOR/panel.lua](../../../brain/src/MIXER/TRESONATOR/panel.lua) |
| The output limiter: `cell::Limiter`, for any cell | [brain/src/CELLS/runtime/Limiter.hpp](../../../brain/src/CELLS/runtime/Limiter.hpp) |
| Tests | [test_tresonator.cpp](../../../brain/test/test_tresonator.cpp) (the filters' slope and whistle, the bass, the matrix, each delay's time, the reverbs, the modulation, the bypass, the limiter, the cell against the network), the panel in [test_cellui.cpp](../../../brain/test/test_cellui.cpp) |

It describes itself as `filter`, a stereo pair in and out. 1 is the left side, 2 the right.

## The network

```
            +------------------- MIX 2-1, FM 2-1 -------------------+
            v                                                       |
 in L --+-> (+) --> FILTER 1 --+--> out L      out R <--+-- FILTER 2 --> ...
        |    ^  ^---FEEDBACK 1-+                        |
        |    | DELAY IN 1      | DELAY FEEDBACK 1       |  the right side is the same,
        +-> (+) --> DELAY -----+                           its way across MIX 1-2, FM 1-2
```

## Values

| Value | Group | What it does |
|---|---|---|
| GAIN | IN | -24 .. +24 dB into it, clipping softly. Over full scale the program's key turns red |
| INTENSITY (ENV - LFO) | LFO | Off in the middle. Right: the LFO runs freely. Left: the input's envelope opens and shuts the LFO, which starts again at its top with each attack; with a slow LFO this is the envelope alone |
| LFO RATE | LFO | A sine, 0.15 .. 22 Hz |
| ENV AMT 1, 2 | LFO | That modulation onto each cutoff, five octaves either way. The LEDs - and + show which way it goes now |
| CUTOFF 1, 2 | FILTERS | 20 Hz .. 18 kHz, 24 dB an octave |
| FEEDBACK 1, 2 | FILTERS | Right: resonance, a whistle from a little past half. Left: positive feedback, a deep and unstable bass, down to a few swings a second |
| MIX 2-1, 1-2 | MATRIX | The other filter's output into this one, either way up |
| FM 2-1, 1-2 | MATRIX | The other filter's output onto this one's cutoff, at audio speed |
| PROGRAM, PARA 1, PARA 2 | DELAY | See below |
| DELAY IN 1, 2 | DELAY | The delay's output into each filter, either way up. At 0 the delay is not heard |
| DELAY FB 1, 2 | DELAY | Each filter's output back into its delay |
| ON | OUT | The foot switch; off it is a wire |
| COMP | OUT | A compressor on both sides alike, its threshold down to -24 dB and its ratio up to 8:1 as it opens, with some gain to make up for it; **30 %** |
| LEVEL | OUT | -24 .. +12 dB, before the limiter |
| MIX | OUT | The network's share; **100 %** |

COMP, LEVEL, MIX and the limiter are not on the box. The limiter is always on: 2 ms ahead, it holds the
output under -0.2 dB whatever the loops do, and so the insert is 2 ms late while it is on.

| Program | PARA 1 | PARA 2 | The LFO moves |
|---|---|---|---|
| CHORUS | rate, 0.1 .. 8 Hz | reverb | the chorus's depth |
| FLANGER | rate, 0.03 .. 4 Hz | reverb | the flanger's depth |
| WAVEGUIDE I: four short pipes | pipe 1, 0.6 .. 30 ms | pipe 2, 0.6 .. 30 ms | pipes 3 and 4 |
| WAVEGUIDE II: six, each side with a fifth and an octave | left, 0.6 .. 30 ms | right, 0.3 .. 15 ms | all of them, a little |
| DELAY I | left, 3 .. 500 ms | right, 3 .. 500 ms | - |
| DELAY II | left, 3 ms .. 1 s | right, 0.6 .. 60 ms | - |
| REVERB I, II: a small and a large room | high-pass, 20 Hz .. 2 kHz | time, 0.2 .. 5 s and 0.6 .. 20 s | the low-pass |

A moved delay time bends the pitch. A program fades out (10 ms) before the next one starts, empty. The
reverbs fall a little faster than their time says (at 4.9 s, 3.8 s was measured): the low-pass in them takes its share.

## Starting points

- Echo through the filter: DELAY I, DELAY IN and DELAY FB at 60 %. Turn DELAY FB up until it grows.
- Pipes: WAVEGUIDE I, DELAY IN 60 %, DELAY FB up, then the cutoffs.
- Bass from a drum: CUTOFF low, FEEDBACK left of the middle.
- No input: FEEDBACK 1 and 2 at 70 %, some FM across, one cutoff low.

## How it works

The loops close within a sample or a few, and so all of it is one cell and one loop over the samples.
The filters run four times as fast (twice from 60 kHz up), each stage of a ladder saturating as a
transistor pair does, the resonance solved within the sample. Positive feedback, MIX and FM come from
the filters' last outputs at that speed. All that goes back passes a coupling capacitor (12 Hz), so the
positive feedback swings instead of sticking at one end. Coming back down, a six-pole Butterworth.

On the brain (Cortex-A72) it takes about **6 % of a core** for each insert, the worst block of 256
frames 0.74 ms (measured 2026-12-16 with everything open, each program). Bypassed it takes nothing.

## What is a guess

The recordings (11 demos on the maker's site) gave three things: the whistle is nearly a sine whose
second harmonic is above its third (so the ladder's pairs have an offset here), it is loud, and little
goes on below 60 Hz (the coupling capacitors). They do not say how the knobs stood, so these are
chosen, not measured:

- how hard the filters saturate, and the level that goes round;
- the range of FEEDBACK, MIX, FM, ENV AMT, DELAY IN and DELAY FB, and every knob's curve;
- what is inside the chorus, flanger, pipes and reverbs: the manual gives their controls and times only;
- the envelope's speed, and the level that starts the LFO again.

The constants are at the top of Resonator.cpp.

## The panel

A rack strip and a full view ([the rack strips](../cells.md#the-rack-strips)).

In the full view the knobs stand where the box has them, spread wider. The arrows are the ways of the sound
(cyan the filters', violet the delay's) and of the modulation (orange), each brighter as its knob is opened. The
pair of lamps at each ENV AMT shows which way that filter is pushed. At the right, behind the line, is what the
box does not have. The strip has the two filters with what crosses between them, PROGRAM, ON, and the CUTOFFs,
FEEDBACKs, PARAs, LEVEL and MIX.
