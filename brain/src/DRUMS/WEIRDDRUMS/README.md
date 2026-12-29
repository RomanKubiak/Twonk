# weirddrums/ — a drum voice, ported

From [WeirdDrums](https://github.com/dfilaretti/WeirdDrums) by Daniele Filaretti, **MIT** (see
`LICENSE`; `UPSTREAM.txt` records the commit it was read at). MIT asks only that the copyright notice
travels with it, so unlike `src/DRUMS/GEONKICK/` this one puts no obligation on the rest of Twonk.

## Ported, not vendored

Nothing upstream could be copied. WeirdDrums is a JUCE plugin and its DSP is built out of
`juce::dsp::ProcessorChain`, `AudioBlock`, `Oscillator`, `Gain`, `WaveShaper` and
`StateVariableFilter`, wrapped in `juce::Synthesiser`, and the brain has no JUCE at all. Copying
`Source/` would have meant dragging JUCE into the brain's build for one cell — a heavy dependency for
a Pi, and against the grain of a core that draws with SDL2 and writes its own DSP.

So the signal path, the parameter ranges and the envelope's arithmetic were reproduced, and the JUCE
primitives written out directly. Two differences are deliberate and marked in the source:

- **The oscillator is computed, not tabulated.** Upstream reads a wavetable of 128 points for the
  sine and 512 for the saw and square. Here the shape is worked out per sample, which is the same
  shape without the table's steps.
- **The filter is a Chamberlin two-pole**, standing in for `juce::dsp::StateVariableFilter`, with the
  same low, band and high outputs and the same 1..5 resonance.

Two oddities upstream has were kept on purpose, because they are what the instrument sounds like:

- **The envelope's multiplier** is `1 + (log(end) - log(start)) / length` — the first terms of an
  exponential rather than the exponential itself. A true exponential is not the same curve.
- **The stray `1 / 1200`** in the pitch expression: a cent of detune that is always there.

## What it is

A hit is an oscillator (sine, saw or square), pitch swept by an envelope up to 1000 Hz above the
note and wobbled by an LFO, under an attack-decay envelope; in parallel, white noise through a low,
band or high pass under an envelope of its own. `MIX` crossfades them, `DISTORT` drives a `tanh`, and
`LEVEL` sets the output. Sixteen controls, in upstream's own order — there is no sustain, this being
a drum.

## As a DRUMSYNTH model

It is the WEIRD model of the drum tracks: a cell for each voice that plays it (`src/DRUMS/DrumSynth.cpp`).
The controls, their names, ranges and defaults (a kick: a 60 Hz sine swept down, a touch of noise, a
little drive) are the core's, `wd.*` in `src/DRUMS/DrumParams.cpp`, and they arrive as the core keeps
them: a choice as its index, times in seconds, frequencies in Hz, the rest in 0..1. A hit comes at
its own frame (`src/CELLS/cell/Drum.hpp`): its level is the velocity, its pitch moves the oscillator,
and the envelopes let go when its gate runs out.
