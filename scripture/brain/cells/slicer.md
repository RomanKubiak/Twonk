# slicer: the LOOP page's SLICER

The SLICER is a sample slicer on the LOOP page's second tab, after
[INTERSECT](https://github.com/tucktuckg00se/INTERSECT) by tucktuckg00se (GPL-3.0). It is a
lighter instrument written for the brain, not a port: INTERSECT's way of working is kept, and
its heavy parts are left out.

Kept from INTERSECT:
- slices on keys;
- the sample's settings on every slice until a slice locks its own;
- chopping by hand, by ear (its lazy chop), at the hits, into equal parts or on the beat;
- loop and ping-pong, reverse, one-shot and choke groups;
- a filter with its own envelope and key tracking;
- a tempo SYNC done by repitching.

Left out:
- stem separation (ONNX models);
- import from a URL;
- the Signalsmith and Bungee stretch engines;
- several samples in one kit, REX2 files and the file browser.

| Part | Where |
|---|---|
| What the core and the cell share: the kit, the sample's two banks, the fields | [brain/src/CELLS/cell/Slicer.hpp](../../../brain/src/CELLS/cell/Slicer.hpp) |
| The cell: 16 voices, each a cubic read, an ADSR and a state-variable filter | [brain/src/LOOP/SLICER/main.cpp](../../../brain/src/LOOP/SLICER/main.cpp) |
| The kit and its edits, handed to the cell (`Slicer`); the cell's stand-in (`SlicerCell`) | [brain/src/LOOP/Slicer.hpp](../../../brain/src/LOOP/Slicer.hpp), [brain/src/LOOP/Slicer.cpp](../../../brain/src/LOOP/Slicer.cpp) |
| The tab | [brain/src/LOOP/SlicerView.hpp](../../../brain/src/LOOP/SlicerView.hpp), [brain/src/LOOP/SlicerView.cpp](../../../brain/src/LOOP/SlicerView.cpp) |
| The test: the edits, the files, and the real cell playing the right frames | [brain/test/test_slicer.cpp](../../../brain/test/test_slicer.cpp) (`make run-test_slicer`) |

## Getting a sample in

- **From the looper.** In the loop editor, set SEND to SLICER and press SEND. The slicer gets
  the edited loop, or only its region when one is selected. With WITH TAPE on, it gets the loop
  as the cassette plays it. The SLICER tab then opens with the sample as one slice.
- **From a WAV.** Pick a file from the loops folder and press LOAD.

THE SAMPLE LASTS sets how many beats the sample spans. A grabbed loop brings its own count.
SYNC and ON GRID need it.

## Chopping

The slices lie end to end across the whole sample, at most 64 of them.

- **AT HITS** cuts at the onsets the looper's markers use (`loopfiles::onsets`), with
  SENSITIVITY from 1 to 10.
- **EQUAL** cuts the sample into 2, 4, 8, 16 or 32 slices.
- **ON GRID** cuts on bars, beats, eighths or sixteenths of the sample's own beats.
- **AUDITION and CHOP** do INTERSECT's lazy chop. AUDITION plays the whole sample; each tap on
  CHOP cuts where it is playing.
- **CUT** makes each tap on the waveform cut there.
- **Moving and joining.** A cut's handle drags it. JOIN merges the selected slice with the next.
  CLEAR goes back to one slice.
- **SNAP ZERO** puts each cut on the nearest zero crossing within 2 ms. A cut is never closer
  than 10 ms to another.

Tap a slice on the waveform, or its pad, to hear it and select it.

## Settings: the sample's and a slice's own

Under SETTINGS OF:
- **SAMPLE** edits the defaults that every slice plays with.
- **SLICE n** edits the selected slice. A knob turned there is locked to that slice: it shows red
  with a star, and later changes to the sample's value no longer move it.
- **Unlocking.** Double-tap a locked knob to unlock it, or press UNLOCK ALL.
- **Cuts and joins.** Cutting a slice in two gives both halves its locks. Joining keeps the first
  slice's locks.

| Field | Range |
|---|---|
| PITCH, FINE | ±24 semitones, ±100 cents |
| VOLUME, PAN | -36 .. +12 dB, L .. R |
| ATTACK, DECAY, SUSTAIN, RELEASE | the amp envelope |
| REVERSE | plays from the end |
| LOOP | OFF, LOOP, PING-PONG: loops while the key is held |
| ONE SHOT | plays to the end whatever the key does (not while looping) |
| CHOKE | groups 1-8: a slice cuts the others of its group in 5 ms |
| SYNC | repitched from the sample's tempo (its beats) to the transport's |
| FILTER, CUTOFF, RESO, DRIVE | low, high or band (Cytomic SVF), with drive before it |
| ENV AMT, ENV DECAY | the filter's envelope, ±48 semitones |
| KEY TRK | the cutoff follows the key (chromatic mode) |

## Keys

- **A SLICE A KEY** puts slice 1 on FIRST KEY (C2 by default), slice 2 on the key above, and so on.
- **ONE SLICE, ALL KEYS** plays the selected slice chromatically, at its own pitch on FIRST KEY.
- **LEVEL** sets the kit's volume.
- **VELOCITY** sets how much a key's velocity sets the level.
- **Playing it from elsewhere.** Its MIDI destination is SLICER: any track, keyboard or sequencer
  whose MIDI OUT is SLICER plays it, and the NOTES sequencers (the 1601, the SCHALTWERK, the DARK TIME, the HIVE) have
  SLICER in the list of what they play. A MIDI controller plays it while its tab is shown. Pitch bend moves it ±2 semitones.
- **Mixer.** It has a mixer track of its own, SLICER, after the Laika. The track is shown while
  there is a sample.

## How the kit reaches the cell

- **Memory.** The kit is the core's, edited on the control thread. It reaches the cell through
  the memory after `cell::Shared` (ABI 12's `extraBytes`, as the sequencer cells use it):
  `cell::SlicerPort`.
- **Banks.** That memory holds two sample banks of 64 s at 48 kHz each, about 49 MB, locked in
  memory while the cell runs.
- **A new sample.** It goes into the bank the cell is not reading. The kit that names that bank
  follows, behind a sequence number (odd while it is being written). The cell takes the kit
  whole at a block's start and then says which bank it reads. Voices reading the old bank stop.
- **A restarted cell** finds the kit where it was. A new host gets the kit again from the core
  (`Slicer::poll`, every frame).
- **AUDITION.** It travels as a count in the panel block, so no press is lost.
- **Playheads.** The voices' playheads come back for the waveform and the pads.
- **Running.** The cell runs while there is a sample (POWER is "has a sample").

## Kept on the media

Two seconds after a change, the kit is written to `<sessions>/slicer/`:
- `kit.json` holds the settings and the slices, with each slice's locked fields by name;
- `sample.wav` is written only when the sample itself changed.

It is read back when the media is opened. Sessions don't carry it; there is one SLICER kit.

## The LOOP page's other tab: GRAB DRY

The looper keeps a third tape: its source before its effects. For the input, that is before the
input's inserts. For a mixer strip or bus, it is before that strip's inserts.
- **GRAB** takes the source with its effects, as before.
- **GRAB DRY** takes the same span without them. It is not offered when the source is the
  output.

On the mixer side, `ChannelMixer::pushInput` carries the input's first two channels as they came
in, next to the processed ones (`inputDryLeft`). A captured strip keeps a copy from before its
inserts (`captureDryLeft`). [test_looper.cpp](../../../brain/test/test_looper.cpp) checks GRAB DRY.
