# mangler: the MANGLER

[![Listen: MANGLER, a tune of 42, an acid line, stairs](../../manual/sounds/acid-mangler.avif)](../../manual/sounds/acid-mangler.webm)

Bytebeat: a formula of `t` heard as sound. It is the [bytebeat-mangler](../../../limbs/mangler/README.md) of the limbs run on the brain.
Its formula compiler, loop, pitch shifter, octaves, FM, shapers, filter, ring modulator, compressor, crusher and stereo stage are that
firmware's own C files (`limbs/mangler/pico/src`), compiled unchanged, so a change there is heard in both.
[Mangler.hpp](../../../brain/src/ACID/MANGLER/Mangler.hpp) and [Mangler.cpp](../../../brain/src/ACID/MANGLER/Mangler.cpp) put the keys, an
envelope, a tempo and the sequencer round it, [ManglerPanel.cpp](../../../brain/src/ACID/MANGLER/ManglerPanel.cpp) draws it,
[main.cpp](../../../brain/src/ACID/MANGLER/main.cpp) is the process. It is one of the [instrument cells](../cells.md#instruments-abi-10): up to
four, `mangler.1.*` to `mangler.4.*`, each with a mixer track (MANGLER, MANGLER 2...) and a MIDI OUT destination.

![The MANGLER](../../manual/images/acid-mangler.png)

## The formula is a parameter

Or rather 48 of them, `text1` to `text48`: three letters in each, six bits a letter, its place in `Mangler::letters` counted from 1.
Every one stays under 2^18, which the six digits a session writes hold exactly. So a formula is saved with a session, set by a
preset and locked by a pattern with no code of its own. `Mangler::packed` and `unpacked` do the sums; 144 letters is the longest.

The controls arrive one by one. The engine takes a new formula when it has stood still for a block, and only if it parses:
otherwise the last good one goes on.

## The speed of t

| CLOCK | `t` in a second |
|---|---|
| AS IS | RATE, and SPEED, OCTAVE and the keys (from middle C) move it |
| IN TUNE | 261.63 x 256 at middle C, or the octave of it nearest to RATE. A plain `t` is then the key's note, or an octave of it |
| TEMPO | 4096 a beat, or the octave of it nearest to RATE. It starts over with the transport |

Two chains run, left and right, from one `t`; they differ in `c` and in the SPACE section. Everything happens at RATE, 8 to 48 kHz, in
blocks of 2 ms, and is brought to the brain's rate by holding each sample (SMOOTH draws lines between them).

## What differs from the limb

- The filter's envelope, attack, release, glide, IN TUNE, TEMPO and the sequencer are new.
- DRIVE, CUTOFF and the other dials are continuous, where the limb has steps.
- The middle of a formula's sound can be anywhere: what goes out passes a 12 Hz high-pass, and a soft limit.

## The pictures

The cell writes what it plays into memory it shares with the core (`Mangler::View`, [the extra bytes](../cells.md)), and the panel draws the last
of it. The picture of the bytes is counted by the panel itself from the formula.

## Cost

0.4 to 2.4 % of one of the Pi 4's cores, by the preset (128 frames at 48 kHz, the synth by itself), with no block over 6 % of its time. The ones
that run at 32 kHz for the keys cost the most.

## Tests

`make test_mangler` in `brain/test`: the formula in and out of the controls, wrong ones, the sound against the same sum in C, the pitch at
every rate, the tempo, drone and gate, the loop, that every knob is heard, garbage in every control, the presets' levels.
`make run-test_synth_cell`: the cell against the same class, sample for sample. For pictures: `TWONK_ACID_MANGLER=1` with
`TWONK_MANGLER_PRESET=n`, `TWONK_MANGLER_SEQ=1`, and `TWONK_MANGLER_EDIT=` what to write at the formula's end.
