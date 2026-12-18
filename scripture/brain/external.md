# EXTERNAL: an effect on the desk as an insert

The insert type EXTERNAL sends a strip's signal out of the interface, through whatever is plugged in
there, and takes it back in its place in the chain. Tracks, synths, input strips, groups, the send buses
and the master can have one; there are 8 at a time, and a slot beyond them passes its signal.

| Part | Where |
|---|---|
| One slot's loop: levels, the dry signal's delay, the measuring | [ExternalLoop.hpp](../../brain/include/ExternalLoop.hpp), [ExternalLoop.cpp](../../brain/src/ExternalLoop.cpp) |
| The loops, the inputs they take and the outputs they send to (`runLoop`) | [ChannelMixer.cpp](../../brain/src/ChannelMixer.cpp) |
| The slots' parameters `<slot>.ext.*`, MEASURE's answers | [ExternalInserts.cpp](../../brain/src/ExternalInserts.cpp) |
| The panel | `MixerView::drawExternal`, [MixerView.cpp](../../brain/src/MixerView.cpp) |
| Tests | [test_external.cpp](../../brain/test/test_external.cpp) |

It is the one insert that is not a cell: it needs the device's channels, which only the core has.

## Setting one up

1. Cable an output or a pair to the effect, and the effect to an input or a pair.
2. Put EXTERNAL in an insert slot, choose SEND TO and RETURN FROM. The interface's outputs and the
   twonk mixer's channels can be sent to, and both come back. Until both are chosen the signal passes.
3. Press MEASURE. After half a second of nothing, a click goes out and the panel reads how long it took.
   The track passes meanwhile.

Keep the return's own input strip down (it starts down), or it is heard twice. The line at the bottom of
the panel says what is in the way: an output that also carries the master, one that the interface does not
have, one that another EXTERNAL uses.

| Control | What it does |
|---|---|
| SEND, RETURN | the levels out and back, from OFF (-40 dB) to +12 dB |
| MIX | 100 %: only what comes back. Below it the dry signal is held back by the round trip, so the two are in step |
| ROUND TRIP | as measured, or by hand |
| ON | off: the signal passes and nothing is sent |
| PLAY STEPS EARLY | a sampler or drum synth track's steps are played ahead by the round trip of its own inserts (80 ms at most), so it is heard on the beat |

Other sources (synths, groups, buses, the master) come out late by the round trip, dry part and all.

## The round trip

It is the device's buffers both ways, and as much as a block of the input's waiting, so it changes with
the interface and its buffer size, and can change by a little when the audio restarts: measure again then.

The click is 1 ms long, 3 dB under full scale, and takes no notice of SEND. The first sound louder than
0.02 and than four times the noise heard before it counts as its return. An effect with no dry sound in it
(a reverb's pre-delay, an echo at 100 %) measures longer by its own delay: turn it dry for the measuring.
