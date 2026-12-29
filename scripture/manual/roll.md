# ROLL: the piano roll

The piano roll is the first tab of the [NOTES](notes.md) page. You draw notes on a grid: pitch goes up, time
goes right. Use it for melodies, chords, bass lines, and for triggering loops and samples at exact places.

It has two voices, each with its own notes, its own length and its own synth.

![The piano roll](images/roll.png)

## Quick start

1. Tap VOICE 1.
2. Set what it plays, in the box next to it.
3. With DRAW lit, tap in the grid for a note, or drag to the right for a longer one.
4. Press play.

## The first row: the voice and the view

| Control | What it does |
|---|---|
| VOICE 1, VOICE 2 | the voice you edit: cyan and pink |
| > ODDY | what the voice plays: a synth, a chip, a drone, the SLICER, the rack, an effect that takes notes, or a MIDI device |
| CH | the MIDI channel, where the target has several |
| MUTE | silences this voice |
| - 32 STEPS + | the length, up to 256 steps. Tap the number for a list |
| X2 | doubles the length and copies the notes into the new half |
| 1/16 | how long a step is |
| SNAP | where notes may start: every 4 steps, a step, 1/2, 1/3 or 1/4 of a step, or FREE |
| FOLLOW | the view moves along with the playing |
| SEE ALL | zooms so that everything fits |
| REC | shows the recording row; see [below](#recording) |
| LANE | shows the lane for velocity and controllers |
| UNDO, REDO | up to 64 changes for each voice |

The ODDY plays two notes at once. When it plays a chord, only the lowest and the highest note sound. The others
are drawn hollow.

## The second row: the tools

| Control | What it does |
|---|---|
| DRAW | draw, move and lengthen notes |
| SELECT | choose notes with a box |
| LINE | draw one note whose pitch follows your finger |
| ERASE | rubs out the notes the finger passes |
| ALL / NONE | chooses every note, or lets go |
| COPY, PASTE | PASTE puts the notes at the region chosen in the ruler, or else at the start of the view. Tapped again, it goes on behind |
| REPEAT | puts the chosen notes again straight after themselves |
| DELETE | removes the chosen notes; the button shows how many |
| -12, -1, +1, +12 | moves them by an octave or a semitone |
| LEGATO | makes each note last until the next |
| QUANTIZE, HUMANIZE, GROOVE, CHOP | open panels; see [below](#the-four-panels) |

The moving and timing tools work on the chosen notes, or on all of them if none are chosen. CHOP needs you to
choose first.

A LINE note plays as a run of semitones: the synth is played again each time the line reaches the next one.

## Fingers

| Gesture | What it does |
|---|---|
| tap an empty place (DRAW) | a note, as long and as loud as the last one |
| drag from an empty place (DRAW) | a note as long as the drag |
| drag a note | moves it, together with all chosen notes |
| drag the end of a note | makes it longer or shorter |
| tap a note twice (DRAW) | deletes it |
| hold a note for half a second | opens its options |
| drag an empty place (SELECT) | draws a box round notes |
| tap a note (SELECT) | adds it to the choice, or takes it out |
| two fingers, moved | moves the view |
| two fingers, pinched | zooms, across and up separately |
| hold a drag against the edge | the view scrolls on |
| touch the keys at the left | plays the note |
| drag in the ruler | chooses a stretch of time and the notes that start in it |
| drag the bar above the ruler | moves through the whole pattern |

The box in the corner shows the note under your finger: name, velocity, place and length.

## The lane

LANE opens a strip under the grid. Draw across the bars to set many values in one stroke. If some notes are
chosen, only those change.

| Control | What it does |
|---|---|
| < VELOCITY > | what the lane shows: velocity, or an event the notes hold |
| + EVENT | adds something else to draw: a parameter, a controller, pitch bend or pressure |

With ERASE, the lane removes the event from the notes you pass.

## A note's options

Hold a note. The panel has three parts.

**The note.** VELOCITY, pitch, length and place, HEAR IT, CHOP, GROOVE, DELETE.

**HOLDS WHILE IT SOUNDS.** + LINK AN EVENT ties something to this note alone: any parameter of the instrument,
pitch bend, pressure or a MIDI controller. When the note ends, the parameter goes back to where it was, unless
you have turned it by hand in the meantime. Bend and pressure go back as well; a MIDI controller keeps its value.
Use it to open a filter for one note, or to throw one hit into a reverb. You find the parameter with the picker
described in [mod.md](mod.md#the-picker).

**STARTS A LOOP OR A SAMPLE.** The note plays a loop from the [LOOP](loop.md) page or a sample from a drum pack.

| Control | What it does |
|---|---|
| LINK…, UNLINK | chooses the sound, or lets it go |
| GATE / ONE SHOT / TOGGLE | plays while the note lasts / to its end / starts with one note and stops with the next |
| LOOP | goes round |
| IN TIME | follows the tempo |
| BY KEY | the pitch follows the note; C4 is as recorded |
| + NOTE / NO NOTE | the synth plays the note as well, or stays silent |
| ATTACK, DECAY, SUST, REL, LEVEL | its volume over time |
| START, TUNE | where in the sound it begins; tuning, 24 semitones either way |

## The four panels

Each panel changes the notes while you turn its settings. KEEP leaves them so; CANCEL puts them back.

**QUANTIZE** pulls notes to the grid.

| Control | What it does |
|---|---|
| grid | from 4 steps to a quarter of a step |
| STRENGTH | how far a note moves towards the grid. Less than full keeps some of your timing |
| SWING | delays every second place; 50 % is straight |
| STARTS, ENDS | which part of the note is moved |

**HUMANIZE** makes it less exact: TIME, VELOCITY and LENGTH say how much, and DICE rolls again.

**GROOVE** has two sides. FEEL lays the accents, timing and lengths of a rhythm over your notes. NEW PART writes a
new part from the notes you have, in the rhythm you pick.

| NEW PART | What it does |
|---|---|
| order | UP, DOWN, UP DOWN, RANDOM, BASS + TOP, CHORDS |
| DENSITY, GATE | how many notes, and how long they are |
| VARY, OCTAVES | how much it changes, and how far up it goes |
| DICE | another version |

**CHOP** cuts notes into pieces, for rolls and stutters.

| Control | What it does |
|---|---|
| INTO | how many pieces, 2 to 32 |
| groove, GROOVE | gives the pieces a rhythm, by this much |
| LEAVE OUT, GATE | drops some pieces; how long the rest are |
| DIES / EVEN / GROWS | the volume along the roll |
| SLOWER / STEADY / FASTER | the speed along the roll |
| CLIMB | the pitch goes up or down, 12 semitones at most |
| WALK ITS SOUND | with a linked sample, each piece starts further into it |

## Recording

REC opens the recording row. STEP puts each key into the next step, with REST, TIE and BACK. REALTIME records as
you play. Choose ONE VOICE, TWO VOICES, or POLY for chords of up to ten notes. CLEAR is tapped twice. The row is
the same as the other sequencers': see [notes.md](notes.md#rec-recording-into-the-steps).

## Playing slices

Set a voice to SLICER, and the rows of the grid become the slices, each with its own little wave at the left.
Draw a new drum loop from the pieces of an old one. The SLICER is in [loop.md](loop.md#the-slicer).

## Tips

- Give the two voices different lengths, such as 32 and 24 steps, and the parts shift against each other.
- Draw at 1/16, then set SNAP to 1/3 STEP for a triplet in one place only.
- The roll goes from C1 to C8. If you see no notes, tap SEE ALL.

More: [the piano roll](../brain/roll.md), [recording](../brain/recording.md).
