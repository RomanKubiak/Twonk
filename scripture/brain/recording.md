# Recording notes from a MIDI controller

A `REC` strip sits under each sequencer that can be recorded: the step sequencers of the Pro-One,
the Wasp, the PIF and the Laika (ACID), and the piano roll, the 1601s, the Schaltwerks and the Dark
Times ([NOTES](sequencers.md)). One sequencer records at
a time; arming another one, or leaving its page, stops the first.

| Button | |
|---|---|
| STEP | Each key played is written to the step under the red cursor, which then moves on. The transport need not run. REST leaves a step empty, TIE holds the last note over one more, BACK returns a step. |
| REALTIME | With the transport standing, the first key starts it and is recorded on the step it starts on. Each key is written to the nearest step. A key a little early goes to the step still to come, and is written once that has been heard, so it does not sound twice. |
| ONE VOICE / TWO VOICES / POLY | TWO VOICES fills two lanes: the lower key goes to the first and the upper to the second. In realtime a held key keeps its lane. POLY is for the piano roll only, see below. |
| lane | Which lane ONE VOICE writes to. |

## The two lanes

- **Pro-One, Wasp**: two pages of the sequencer. The second has the destination `PITCH OSC B`
  (Pro-One) or `PITCH OSC 2` (Wasp), the pitch of the second oscillator alone. TWO VOICES sets the pages
  up. Both lanes share the gate, so a step is ON when either has a note.
- **PIF**: it has one voice, so there is no TWO VOICES.
- **Piano roll**: two notes on the same step, or with POLY up to ten.
- **1601**: its two rows; TWO VOICES puts it on 8/2. In 16/1 both rows are one lane of sixteen. A note
  outside a row's RANGE widens the range by octaves, and the other sliders keep their notes.
- **Schaltwerk**: two of its eight tracks, one after the other. A step's note is written as its
  distance from the track's note, with its velocity.
- **Dark Time**: its two rows; linked 1-16 they are one lane, and TWO VOICES unlinks them. Recording puts
  RANGE on 5V and QUANTIZE and TRANSPOSE off, and moves the ROOT by octaves, so that a knob reaches five
  octaves of semitones. The other steps keep their notes. A rest is the step's switch on OFF.

The last three have no note lengths: TIE writes the note again on the next step.

## The piano roll: POLY and the zoom

POLY takes up to ten keys at once. STEP: a chord replaces what was on the step, and the next step
comes when all its keys are up. REALTIME: notes are added to those already there, so each time round
adds to the last; each note has its own length. (ONE VOICE and TWO VOICES replace what they play over.)

A voice whose output is ODDY sounds only the lowest and the highest note of a chord; the others are
recorded and drawn hollow. On any other output every note is sent.

The header has the zoom: 4, 8, 16, 32 or all steps across, and 1 to 3 octaves up. In TAP mode a drag
moves the roll. While it records, the roll follows the step, and a key out of sight brings its row in.

While a sequencer records, a key held on the controller has the voice, and the sequencer takes it
back when the key is let go.

## When nothing is recorded or heard

- "no keyboard is listened to": every MIDI input has its PLAY off. Turn the controller's on in
  CONFIG > MIDI.
- "not heard: ...": the notes are recorded, but the lane plays nothing, and this is why (its output
  is OFF, the track is not on, the sequencer is stopped).
- REALTIME turns on a 1601's RUN, a Schaltwerk's Start and a Dark Time's Start/Stop by itself.

## In the code

`NoteRecorder.hpp` has the recorder and `rec::Target`, which a sequencer implements to be recorded
(`StepSeqTarget`, `RollTarget`, and `Seq1601Target`, `SchaltwerkTarget`, `DarkTimeTarget` in
`SeqRecord.hpp`). `RecordStrip.hpp` draws the strip. `App::liveFrame` feeds it what
`LivePlay` heard. Test: `make run-test_recorder` in `brain/test`.
