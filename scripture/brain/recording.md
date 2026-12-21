# Recording notes from a MIDI controller

A `REC` strip sits under each sequencer that can be recorded: the step sequencers of the Pro-One,
the Wasp, the PIF and the Laika (ACID), and the piano roll, the 1601s, the Schaltwerks and the Dark
Times ([NOTES](sequencers.md)). One sequencer records at
a time; arming another one, or leaving its page, stops the first.

| Button | |
|---|---|
| STEP | Each key played is written to the step under the red cursor, which then moves on. The transport need not run. REST leaves a step empty, TIE holds the last note over one more, BACK returns a step. |
| REALTIME | The sequencer runs and each key is written to the nearest step. A key a little early goes to the step still to come, and is written once that has been heard, so it does not sound twice. |
| ONE VOICE / DUO | DUO fills two lanes: the lower key goes to the first and the upper to the second. In realtime a held key keeps its lane. |
| lane | Which lane ONE VOICE writes to. |

## The two lanes

- **Pro-One, Wasp**: two pages of the sequencer. The second has the destination `PITCH OSC B`
  (Pro-One) or `PITCH OSC 2` (Wasp), the pitch of the second oscillator alone. DUO sets the pages
  up. Both lanes share the gate, so a step is ON when either has a note.
- **PIF**: it has one voice, so there is no DUO.
- **Piano roll**: two notes on the same step.
- **1601**: its two rows; DUO puts it on 8/2. In 16/1 both rows are one lane of sixteen. A note
  outside a row's RANGE widens the range by octaves, and the other sliders keep their notes.
- **Schaltwerk**: two of its eight tracks, one after the other. A step's note is written as its
  distance from the track's note, with its velocity.
- **Dark Time**: its two rows; linked 1-16 they are one lane, and DUO unlinks them. Recording puts
  RANGE on 5V and QUANTIZE and TRANSPOSE off, and moves the ROOT by octaves, so that a knob reaches five
  octaves of semitones. The other steps keep their notes. A rest is the step's switch on OFF.

The last three have no note lengths: TIE writes the note again on the next step.

While a sequencer records, a key held on the controller has the voice, and the sequencer takes it
back when the key is let go.

## When nothing is recorded or heard

- "no keyboard is listened to": every MIDI input has its PLAY off. Turn the controller's on in
  CONFIG > MIDI.
- "not heard: ...": the notes are recorded, but the lane plays nothing, and this is why (its output
  is OFF, the track is not on, the sequencer is stopped).
- REALTIME turns on a 1601's RUN, a Schaltwerk's Start and a Dark Time's Start/Stop by itself; the
  transport's PLAY is still yours to press.

## In the code

`NoteRecorder.hpp` has the recorder and `rec::Target`, which a sequencer implements to be recorded
(`StepSeqTarget`, `RollTarget`, and `Seq1601Target`, `SchaltwerkTarget`, `DarkTimeTarget` in
`SeqRecord.hpp`). `RecordStrip.hpp` draws the strip. `App::liveFrame` feeds it what
`LivePlay` heard. Test: `make run-test_recorder` in `brain/test`.
