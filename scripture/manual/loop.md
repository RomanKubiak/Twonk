# LOOP: grabbing, editing and slicing

The LOOP page listens all the time. When something good has just been played, you take it afterwards: tap GRAB and
the last bars are a loop, already in time. You can then edit it, play it from a cassette, send it to a drone, or cut
it up and play the pieces from keys.

The page has two tabs, LOOPER and SLICER.

![The LOOP page: a loop in the editor](images/loop.png)

## Quick start

1. Choose the SOURCE.
2. Set LAST to 4 BARS.
3. Play, with the transport running.
4. Tap GRAB. It waits for the next bar line, then takes the four bars that end there.
5. The loop lands in a rack on the right and in the editor below. Tap PLAY next to it.

## LIVE INPUT

| Control | What it does |
|---|---|
| SOURCE | what is listened to: the input (both sides, or one), the output, any strip on the mixer, or a send bus |
| LAST … BARS | how much a grab takes, 1 to 32 steps, beats or bars |
| GRAB | takes it, as it sounds after the source's effects |
| GRAB DRY | takes the same stretch from before its effects |
| GRAB OUT | takes what the whole instrument is playing, whatever the source is |
| LAND AS | DIGITAL: plays as recorded. CASSETTE: plays from a tape |
| MUTE INPUT | takes the inputs out of the mix. The looper still hears them |

While the transport runs, a grab waits for the next step, beat or bar. The button shows three dots; tap it again to
call it off. With the transport stopped, it takes everything up to now.

It remembers 64 seconds. At a slow tempo that is less than 32 bars: at 120 BPM it is exactly 32.

## RACKS

A rack holds loops that belong together, and has its own strip on the [mixer](mix.md). There can be eight.

| Control | What it does |
|---|---|
| + RACK | a new, empty rack |
| SYNC BAR | what PLAY waits for: nothing, a beat, or 1, 2 or 4 bars |
| LOAD FILE | brings in the WAV file chosen beside it |
| LOAD RACK | brings back a saved rack as a new one |
| RACK 1 | selects the rack; grabs land there |
| SAVE | stores the rack, its audio and settings, under the date and time |
| REMOVE | takes the rack away, **at once** |
| PLAY / PAUSE | starts or stops a loop. It says WAIT until its time comes |
| the waveform | tap it to edit the loop |

Loops follow the tempo like a tape: a faster tempo makes them higher as well. They need the transport to run.

**Save racks you want to keep.** The loops themselves are not part of a session, only a saved rack is stored.

## The editor

Drag across the waveform to choose a region.

| Control | What it does |
|---|---|
| CUT | silences the region |
| SLICE | splits the loop in two at the region's start. Together the halves still play the whole loop |
| TRIM | keeps only the region |
| UNDO | takes back the last change |
| DELETE | removes the loop from the rack |
| GAIN, APPLY | set a volume from -24 to +12 dB, then put it on the region, or on the whole loop |
| effect, APPLY FX | choose an effect and hear it on the playing loop. Its knobs appear beside it. APPLY FX makes it part of the recording |
| /2, x2 | for a loaded file whose length was guessed wrongly: it counts as half or twice as many beats |
| MUTE RACK | silences the whole rack |

UNDO goes back one step only, so listen before you change the next thing.

### Hits and markers

| Control | What it does |
|---|---|
| SNAP | where the region's edges land: OFF, on the HITS found in the sound, on BEATS or on 16THS |
| DETECT | 0 to 10: higher finds softer hits |
| SLICE AT MARKERS | cuts the loop at every marker at once |

The slices keep their places in the loop. Pause a few of them to thin out a rhythm, or put different tape settings on one.

### DIGITAL and CASSETTE

PITCH changes the speed of the loop by up to 10 %, and the tune with it. Away from the middle, the loop slowly drifts off the
bar, as a tape would; the next start of the transport puts it back.

With CASSETTE the loop plays from an old tape. PAUSE winds it down and PLAY winds it up. Start from one of the tapes, FRESH C60,
HOME C90, WALKMAN or WORN OUT, then turn:

| Knob | What it does |
|---|---|
| WOW | a slow waver in pitch |
| FLUTTER | a fast one |
| AGE | less treble, more worn |
| SATURATE | drives the tape harder |
| HISS | noise |
| DROPOUTS | moments where the sound falls away |

### SEND

| Control | What it does |
|---|---|
| DRONE 1 / SLICER | where it goes |
| WITH TAPE | sends it as the cassette plays it |
| SEND | does it |

A drone plays the loop as grains or as a wavetable: see [drone.md](drone.md). The SLICER gets the region if one is chosen, else the
whole loop.

## The SLICER

![The SLICER](images/loop-slicer.png)

The SLICER cuts one sample into as many as 64 pieces and puts each on a key. Use it to play a break in a new order, or
one chord at many pitches.

### Getting a sample in

Send a loop from the editor, or choose a WAV and tap LOAD. Then check THE SAMPLE LASTS, the box with BEATS: SYNC and
ON GRID need the right number. A grabbed loop knows its own.

### Cutting

| Control | What it does |
|---|---|
| SENS, AT HITS | cuts where the hits are; a higher SENS finds softer ones |
| PARTS, EQUAL | cuts into 2, 4, 8, 16 or 32 equal parts |
| BEATS, ON GRID | cuts on bars, beats, 8ths or 16ths |
| AUDITION, CHOP | plays the sample. Tap CHOP in time, and each tap cuts there |
| CUT | while it is lit, each tap on the waveform makes a cut |
| SNAP ZERO | moves cuts a little so that they do not click |
| JOIN | joins the chosen slice with the next |
| CLEAR | back to one piece |

Drag the small handle at the bottom of a cut to move it. Tap a slice, or its pad at the right, to hear and choose it.

### One setting for all, or for one slice

SETTINGS OF decides what the knobs change.

- **SAMPLE**: every slice.
- **SLICE 3**: only the slice you chose. A knob turned here turns red and gets a star. It no longer follows the sample's
  setting. Double-tap the knob to let it go, or use UNLOCK ALL for the whole slice.

| Control | What it does |
|---|---|
| PITCH, FINE | tuning, 24 semitones and 100 cents either way |
| VOLUME, PAN | level and place |
| ATTACK, DECAY, SUSTAIN, RELEASE | the volume over time |
| REVERSE | plays backwards |
| LOOP | goes round, or to and fro (PING-PONG), while the key is held |
| ONE SHOT | plays to the end, however short the key |
| CHOKE | slices in the same group cut each other off, like an open and a closed hi-hat |
| SYNC | changes the speed, and the pitch, to fit the tempo |
| FILTER, CUTOFF, RESO, DRIVE | low, high or band pass, with drive before it |
| ENV AMT, ENV DECAY | the filter opens with each hit and falls back |
| KEY TRK | the filter follows the key, when one slice is on all keys |

### Playing it

| Control | What it does |
|---|---|
| FROM C2 | the key of the first slice |
| A SLICE A KEY / ONE SLICE, ALL KEYS | each key a slice, or the chosen slice at every pitch |
| LEVEL, VELOCITY | the volume of everything, and how much your touch counts |

A keyboard plays it while the tab is shown. Any sequencer can play it: choose SLICER as its target. The
[piano roll](roll.md#playing-slices) shows the slices in its rows. It has its own mixer strip.

There is one SLICER kit for the whole instrument. It is kept on the drive as you leave it and does not change with the
session.

## Files from a computer

The instrument has a folder called *twonk* on your network. Put WAV files in its LOOPS folder, or in a folder inside that; in a
few seconds they are in the looper's and the slicer's lists. Saved racks are there as well. The SLICER folder has the current kit.

## Sending loops to the server

You can play with others through a loop server. Its settings are on CONFIG > NETWORK, not on this page
([config.md](config.md)). There the instrument records its whole output, loop by loop.

| Control | What it does |
|---|---|
| ADDRESS, PORT, USER, PASSWORD | the server and your login on it |
| CONNECT | logs in. The first one on the server leads the tempo; the others follow, start and stop with it |
| RECORD LOOPS | records the output as the transport plays, one loop after another |
| 4 BARS | the length of a loop |
| UPLOAD LAST LOOP | sends the last one that was complete |
| UPLOAD EVERY LOOP | sends each one as it ends |

A loop counts only if it played through without a stop. Once you are connected, tapping the NET block in the top bar also sends the last loop. Loops in
your racks are not sent from here.

## Typical uses

- **Resample.** GRAB OUT, mute what played, and carry on over the loop.
- **Try another effect.** GRAB DRY the guitar you just played, then choose an effect in the editor.
- **New break from an old one.** Send a drum loop to the SLICER, AT HITS, and draw it anew in the roll.
- **Pad from nothing.** Grab one chord and send it to the drone.

More: [the slicer](../brain/cells/slicer.md), [files on the network](../brain/share.md).
