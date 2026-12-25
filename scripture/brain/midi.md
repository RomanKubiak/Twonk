# MIDI: devices plugged in and out, and the clock

CONFIG > MIDI lists the devices, what each is used for, and the MIDI MONITOR.

## Plugged in, unplugged

`MidiPortWatch` subscribes to the ALSA sequencer's own announcements (System:Announce) and is asked
every frame. Each device that comes or goes

- is a line in the MIDI MONITOR (green PLUGGED IN, red UNPLUGGED; none while it is on PAUSE) and in the log:
  `midi: CH345 MIDI 1: PLUGGED IN   IN + OUT  USB 1a86:752d  (44:0)`,
- updates the device list at once,
- is let go of or connected again by everything that uses it: the outputs and the clock (`MidiHub`),
  the controllers, THRU, PLAY and the CTRLR page.

Comparing lists of names is not enough: ALSA drops the connections when a device goes, RtMidi goes on
sending into nothing, and a device plugged back in quickly has the same name and numbers as before.

Twonk's own ports and Midi Through are not reported. The cells' own MIDI ports are not told: they
look at the list every two seconds. The Evolver, Odyssey and MXR links watch for their own devices.

## The clock out

A device gets the clock when both OUT ENABLED and CLOCK OUT are on; CLOCK OUT is not lit otherwise.
The line CLOCK NOW says what is really sent: the tempo measured from the ticks that went out, the
devices they went to, and the ones that should get it but are not connected.

- 24 ticks a quarter note, timed to the audio, on a thread of its own (SCHED_FIFO 70).
- START when the first beat is heard. In the middle of a song: SONG POSITION, then CONTINUE on the
  next 16th. STOP when the transport stops.
- CLOCK WHILE STOPPED keeps the ticks going between songs; off, a stopped transport sends nothing.
- A device plugged in while playing gets SONG POSITION and CONTINUE on the next 16th.


## The clock in (SYNC: MIDI)

CLOCK IN marks the one device whose clock is followed (its IN has to be enabled); marking another
moves it. Marking one switches SYNC on the top bar to MIDI; INT there stops following without
forgetting the device, and the choice is kept. Under SYNC it says LOCK while the clock comes in and
WAIT while it does not. The line CLOCK IN under the devices has the tempo, the device and its position.

- START plays from the top, SONG POSITION and CONTINUE from there, STOP pauses.
- A clock that only ticks sets the tempo; PLAY pressed here then stays on its ticks.
- STOP pressed here holds until the clock's next START, or PLAY, which joins it where it is.
- When the clock is lost the song plays on at the last tempo, and is picked up again when it is back.
- In a network session someone else leads, the leader's time wins.
- CLOCK OUT goes on as ever, so other devices follow along. Do not send it to a device that passes its
  input on to the output CLOCK IN listens to.

`MidiClockIn` stamps each tick as it comes, on a SCHED_FIFO 70 thread. `ClockFollower` fits a line
through the last 96 ticks (four beats): the tempo in tenths, and where the clock is now. When four
ticks in a row leave the line the tempo was turned, and it starts from the newest ones. `MidiSync`
keeps the transport on that line once a frame, as heard, so the audio latency is made up for. In the
tests it stays within 2 ms of a clock with 1 ms of jitter. The first beat after a START is late by the
latency and up to a frame, since nobody knows of it before it comes; the next look catches up.

## How many devices

64 have a slot (`midi.dev.0` to `.63`); one unplugged keeps its own. ALSA's sequencer takes 64
clients of all programs together, and RtMidi makes one for every port it opens, so the monitor and
PLAY listen to all their inputs on one client each (`SeqInputs`). About 35 outputs can be enabled at
once. The cells are shown the first 32 devices each way.

The internal instruments' destination numbers come after the devices' and moved from 24-31 to 72-79
when the slots went from 16 to 64 (2026-12-21): a MIDI OUT to one of them in an older session has to
be chosen again.

A keyboard that is unplugged (or drops off USB by itself) with keys down never sends their ends. So the
core sends them when the port goes: every note, held pedal and bend it left, to where each began. The same
happens when the port is patched on ROUTING, or taken off PLAY. `test_liveplay` checks it (part of
`make test-midi`).

## Tests

`make test_clockin` checks the clock in with a simulated one. `make test-midi` in `brain/test` runs the rest against ALSA's real sequencer, with a second program as the
device. It needs libasound and `/dev/snd/seq`, so it is not part of `make`; the Makefile has the
podman command. To see what a USB device is really sent, read `Tx bytes` in `/proc/asound/cardN/midi0`:
36 a second is 90 BPM.
