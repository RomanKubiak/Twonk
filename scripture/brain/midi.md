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

CLOCK IN is stored but nothing follows it yet.

## Tests

`make test-midi` in `brain/test` runs both against ALSA's real sequencer, with a second program as the
device. It needs libasound and `/dev/snd/seq`, so it is not part of `make`; the Makefile has the
podman command. To see what a USB device is really sent, read `Tx bytes` in `/proc/asound/cardN/midi0`:
36 a second is 90 BPM.
