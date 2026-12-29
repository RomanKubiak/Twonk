# brain: parameter locks (DRUMS)

A parameter lock holds one value of a track's sound for as long as a step lasts; when the step is over the
value is again what it is set to. Each lock is a lane of steps under its track, and a track can have any number
of them.

## Using them

Open a track (tap its hexagon) and tap `+ PARAMETER LOCK`: a list of everything its sound has, the track's own
values first. The lane then stays under the track, in the list of tracks too.

| On a lane's step | Does |
|---|---|
| tap | on, off; a new one starts with the value set last on that lane |
| drag up or down on one that is on | its value |
| drag sideways | paints steps on or off, over other lanes too |
| hold | VALUE and STUTTER; a tap on VALUE takes the value as it is set now, on STUTTER back to 1 |

A tap on a lane's name locks another parameter with the same steps; holding it asks whether to remove the lane.

- A lane has its track's length, division, swing, nudges and groove. A muted track's locks do not run either.
- A step need not have a hit: a lock there changes what still rings.
- **STUTTER** splits the step in up to 16 parts and holds the value in the first half of each. With as many hits
  in the step's own STUTTER, every hit has the value and what follows it does not.
- A lock is the value itself, over the step's CUT, RESO and DECAY. Two lanes on one parameter: the lower one.
- A knob turned while its value is locked is heard once the step is over.

## What can be locked

| Track | Parameters | From |
|---|---|---|
| sampler | SOUND, VELOCITY, CUTOFF, RESO, ATTACK, DECAY, SUSTAIN, RELEASE | the step's sample; SOUND and VELOCITY belong to a hit, so STUTTER picks which hits have them |
| drum synth | every control of its model | the audio block the step begins in |
| drum machine | every value of its cell, other tracks' and the common ones too, and VELOCITY | the step's sample |

CUTOFF and RESO need the track's FILTER on. A drum synth's lane whose model is no longer chosen does nothing until
it is chosen again. MIDI tracks have none, and the mixer's faders and pans are not lockable.

## How it works

| Part | Where |
|---|---|
| Lanes and steps | [brain/src/DRUMS/ParamLock.hpp](../../brain/src/DRUMS/ParamLock.hpp), kept in `Track` |
| What can be locked, and where it goes | [brain/src/DRUMS/ParamLocks.hpp](../../brain/src/DRUMS/ParamLocks.hpp) |
| To a cell | [brain/src/CELLS/cell/Lock.hpp](../../brain/src/CELLS/cell/Lock.hpp) |
| The sampler's controllers | [brain/src/SAMPLER/CcLocks.hpp](../../brain/src/SAMPLER/CcLocks.hpp) |
| Tests | `test_locks`, `test_drum_cells`, `test_session` |

`App::triggerSteps` queues a step's locks with its hits, a tenth of a second ahead. Each lock is sent with its
own length, so none can be left hanging when the transport stops.

For a cell a lock is three events on the ring that takes its notes, with status bytes that are none of MIDI's.
The runtime (`src/CELLS/runtime/Cell.cpp`) takes them out, cuts the block where a value changes and calls `setParams`
and `process` for each piece: a cell needs nothing for it but the current runtime. At most 60 begin in one block
per machine; more than that start a block later, so that the notes always fit.

In a session, a `lock` line for each lane and a `lockstep` line for each of its steps.
