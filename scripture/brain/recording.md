# Recording notes from a MIDI controller

A `REC` strip sits under each sequencer that can be recorded: the step sequencers of the Pro-One,
the Wasp, the PIF and the Laika (ACID), and the piano roll (NOTES > ROLL). One sequencer records at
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

While a sequencer records, a key held on the controller has the voice, and the sequencer takes it
back when the key is let go.

## In the code

`NoteRecorder.hpp` has the recorder and `rec::Target`, which a sequencer implements to be recorded
(`StepSeqTarget`, `RollTarget`). `RecordStrip.hpp` draws the strip. `App::liveFrame` feeds it what
`LivePlay` heard. Test: `make run-test_recorder` in `brain/test`.
