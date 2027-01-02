# ARRANGE: the whole song

ARRANGE shows your song from its first bar to its last. Each track belongs to something that can be played or turned: a
synth, a drum kit, a machine on a MIDI cable, a sound file, or a knob. On the tracks you put clips, single events and curves.

![A song](images/arrange.png)

## LOOP or SONG

This switch is in the top bar beside STOP, and again on this page. It decides what PLAY does:

| Setting | What plays |
|---|---|
| LOOP | everything runs round and round, as on the other pages. The song is silent |
| SONG | the song, from the red cursor to its end. There it stops |

Switch to SONG while the music runs, and the song starts at the next bar. In SONG the numbers at the top right are the
song's bars, and the thin bar under them shows the whole song: tap it to go there.

The song's end is the end of the bar with the last clip, event or curve point in it.

## Quick start

1. Make some patterns first: a kit on [DRUMS](drums.md), a bass on [ACID](acid.md), chords on [POLY](poly.md).
2. On ARRANGE tap + TRACK, then ALL GENERATORS. Every sequencer you use gets a track with a clip of four bars.
3. Drag the clips to where you want to hear them. Drag a right end to make a clip longer.
4. Tap SONG, then play.
5. Tap + TRACK, TURNS, and choose a filter's cutoff. Take the DRAW tool and draw how it opens over the song.

## Around the page

| Control | What it does |
|---|---|
| TO START | the cursor to bar 1 |
| CYCLE | repeats the yellow stretch of the ruler, without a gap. You set the stretch by dragging along the ruler |
| OTHERS PLAY / OTHERS REST | sequencers that have no clip in the song: they play on through all of it, or are silent |
| + MARK | a name at the cursor: INTRO, DROP … Tap its flag to go there, or to give it another name |
| UNDO, REDO | the last 40 changes |
| FIT | the whole song in sight |
| ZOOM, TRACKS | along, and how high the tracks are |
| FOLLOW | the page turns with the music |
| SNAP | what you move falls on: bars, beats … or anywhere (OFF) |
| COPY, PASTE, DOUBLE | PASTE puts it at the cursor, on the chosen track. DOUBLE puts it right behind itself |
| MUTE, DELETE | the chosen clip |

**The ruler:** a tap goes there, also while it plays. **The strip above it** is the whole song; drag the white frame.

**With the fingers:** drag an empty place to move about. Two fingers apart zoom in, along or up. On a PC the wheel
scrolls, with SHIFT it goes along, with CTRL it zooms.

### The tools

| Tool | On an empty place | On a clip, event or point |
|---|---|---|
| HAND | drag: moves the view | tap: opens it below. Drag: moves it, also to another track of its kind. Drag an end: longer or shorter |
| DRAW | a new clip, as long as you draw it. On a sound track it asks for a file. On a curve it draws the line | as HAND |
| EVENT | puts an event there | as HAND |
| CUT | | cuts the clip in two where you tap. Both sound as before |
| ERASE | | takes it out. Drag over several |

A clip put on top of another takes its place only where it lies.

## Tracks

![A new track](images/arrange-new.png)

| Kind | What it is for |
|---|---|
| PLAYS | a synth, a chip, a kit, one drum, or a MIDI output. It takes notes, clips of sequencers and MIDI events |
| SOUND | WAV files and the loops of your LOOP racks |
| TURNS | one knob of any page, or a MIDI controller, as a curve over the song |

M silences a track, S leaves only the tracks with an S. Tap a track's name to open it:

![A track](images/arrange-track.png)

- **PLAYS …** changes what it plays. For a MIDI output set the channel, CH, too.
- **DRAW MAKES NOTES**, or the name of a sequencer: what the DRAW tool puts on this track.
- **+ A CURVE UNDER IT** adds a TURNS track for one of its knobs.
- **REPEAT, INSERT SPACE, TAKE OUT** work on *all* tracks, over the yellow stretch of the ruler. REPEAT makes your
  chorus twice as long and moves everything after it.

## Clips

### Of a sequencer

![A sequencer's clip](images/arrange-pattern.png)

The sequencer is **heard only inside its clips**. This works for the DRUMS tabs, the 303s, the MC-202, the steps of the ACID
synths, the POLY and CHIP sequencers, and everything on NOTES. You go on writing the pattern on its own page, and it changes
everywhere in the song.

MAKE IT NOTES turns the clip into notes of its own, which you can then change just here. It works for drum kits, 303s, the
piano roll and the POLY and CHIP sequencers. Notes do not carry a drum kit's locks.

An MC-202 follows the song only with its SYNC on, and an ACID synth's steps with their clock on TEMPO.

### Of notes

![Notes](images/arrange-notes.png)

| Do this | and |
|---|---|
| tap an empty place | a note, as long as LEN and as loud as VEL |
| drag a note, or its right end | moves it; longer or shorter |
| tap a note twice | takes it out |
| draw along the bottom | how hard the notes are struck |
| drag an empty place, or two fingers | moves and zooms the view |

HOLDS is how much music the clip has. Make the clip longer than that on the song, and it repeats. X2 writes it twice, so
that the second half can differ. PITCH moves the chosen note, or all of them when none is chosen. TO GRID straightens them.
FULL gives the notes the whole page.

### Of sound

![A sound](images/arrange-audio.png)

Files come from the `loops`, `audio`, `samples` and `recordings` folders of your media folder. A loop chosen from a LOOP rack is saved as a file first, in
`loops/arrange`, so that it stays with the song.

| Control | What it does |
|---|---|
| AS RECORDED | at its own speed |
| FITS 4 BARS | faster or slower, so that it lasts these beats at any tempo. **Its pitch changes with it**, as on tape |
| ROUND / ONCE | again and again, or silence when it is over |
| WHOLE LENGTH | the clip as long as the file |
| GAIN, FADE IN, FADE OUT | |
| FROM | where in the file it begins |

The sound goes through the mixer's strip LOOP 1 to 8, whichever the track has, with its level and effects. All files together may
take 600 MB of memory, about 25 minutes of stereo; the longest single file is 15 minutes.

## Events

![An event](images/arrange-event.png)

An event happens once, at its place.

| Event | What it does |
|---|---|
| CONTROLLER, PROGRAM, BEND, PRESSURE | to what the track plays |
| MESSAGE | any MIDI message, typed as bytes: `F0 7E 7F 09 01 F7`. The frame is green when it is whole. Its channel becomes the track's |
| VALUE | sets a knob once, and leaves it there |
| SET, CLIP, STOP CLIPS | starts or stops clips of the [TON4BLE](ton4ble.md) page |

SEND NOW tries it. The chips, the 303s, the ODDY board and the drums take notes only: use VALUE or a curve for their knobs.

When you start in the middle of a song, the last controllers and programs before that place are sent first, and long notes
that should be sounding are struck. Your outboard synth has the right sound wherever you begin. A MESSAGE is only
sent when its own place comes.

## Curves

![A curve](images/arrange-curve.png)

Draw with the DRAW tool, or tap single points. SNAP says how close together the points of a drawn line are. The shapes, UP to
CHANCE, fill the yellow stretch of the ruler.

![A point](images/arrange-point.png)

Tap a point to set it exactly, to bend the line after it, or to hold its value up to the next.

While the song plays, the curve has the knob. When it stops, the knob goes back to where it was.

## Tips

- Give an external synth a PROGRAM event at bar 1, and the session always finds its sound.
- Put the chorus between the yellow marks and CYCLE it while you work on it.
- Pattern lengths: CYCLE over whole bars keeps your sequencers in step with the song.
- A SET event starts a whole row of TON4BLE clips: arrange the big parts here, play with the clips there.

More: [the engine behind it](../brain/arrange.md), [ton4ble.md](ton4ble.md), [mix.md](mix.md).
