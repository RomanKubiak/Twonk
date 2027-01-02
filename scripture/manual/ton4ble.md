# TON4BLE: clips, sets and songs

TON4BLE is a grid of clips. A clip is a short thing that repeats: a pattern, an arpeggio, a curve, or a sequencer from
another page. You start clips by touch, alone or a whole row at once, and they always come in on the beat. Record
what you start, and you have a song.

![The grid of clips, with one set playing](images/ton4ble.png)

## Quick start

1. Tap an empty cell, then NOTES.
2. Choose what the clip plays: a synth, a chip, a drum, a kit, or a MIDI output.
3. Touch a step's number, then keys. This is the same sequencer as on the [POLY](poly.md) page.
4. Tap the triangle at the clip's left. The transport starts if it stands.
5. Make another clip under it and start it: it waits for the next bar, then takes over.
6. Fill more columns, and tap SET 1, SET 2 … at the right to start whole rows.

## The grid

There are 16 columns and 32 rows. **One clip plays in each column.** What a clip plays is its own choice, so a column
is not tied to an instrument: use one for each part of your music.

| Control | What it does |
|---|---|
| the triangle | starts the clip at the next line. It blinks while it waits; tap it again to call it off |
| the square | the clip plays: a tap stops it at the next line |
| the rest of the clip | opens it below. Tap it again to close it |
| a column's number | what plays there, and how far it is. A tap stops the column |
| SET | starts every clip of the row together |
| STOP ALL | stops every column, and the song |
| 9-16, UP, DOWN | the other columns and rows |
| ON 1 BAR | the line that starts and stops wait for: 1/16, 1/4, 1/2, 1, 2 or 4 bars |
| EMPTY STOPS / EMPTY PLAYS ON | what a SET does to a column it has no clip for: stops it, or leaves it playing |

A clip starts from its own beginning, wherever the music is. When you stop the transport, the clips stay chosen; they
start from the top with the next play.

## The four kinds of clip

![A new clip](images/ton4ble-new.png)

| Kind | Colour | What it is |
|---|---|---|
| NOTES | pink | a pattern of up to 64 steps, up to four notes at once |
| ARP | blue | a chord played as an arpeggio |
| CURVE | yellow | a drawn line that turns a knob |
| SOURCE | green | a sequencer of another page |

These are the same for all of them:

| Control | What it does |
|---|---|
| LOOP | it repeats until you stop it |
| THEN STOP, AFTER 2 | it stops after that many times through |
| THEN NEXT, AFTER 2 | then the clip under it starts. Under the last of a group of clips comes the first one, so a few clips in a column can take turns for ever |
| COPY, then PASTE in an empty cell | another one like it |
| DELETE | tap it twice |
| FULL | the clip has the whole page |

### NOTES

![A clip of notes](images/ton4ble-notes.png)

PLAYS chooses the instrument. With a whole kit, each note plays the sound that has it; the keys from C2 up are the kit's
sounds in their order. For a MIDI output choose the channel, CH, too.

The step editor is explained in [poly.md](poly.md). A clip has no PLAY button in it, because the clip is what starts it.
In FULL there is also the row to record a MIDI keyboard.

### ARP

![An arpeggio](images/ton4ble-arp.png)

Touch keys to put them into the chord, and again to take them out. You do not have to hold them. Then choose the step, the
order (UP, DOWN, CONVERGE, WALK …), a scale to run through, the octaves, GATE and VEL. The drawing shows the notes in
the order they come.

The length, 1/4 to 32 BARS, only matters for THEN STOP and THEN NEXT.

### CURVE

![A curve](images/ton4ble-curve.png)

Draw with a finger. TURNS chooses the knob: almost any of the instrument, by its page. Under MIDI CONTROLLER are the outputs:
choose one, then the channel, CH, and the number, CC.

| Control | What it does |
|---|---|
| UP, DOWN, HILL, SINE, SQUARE, FLAT | a shape to start from |
| CHANCE | another one by chance each time |
| TURN OVER, X2 | upside down; twice as fast |
| SMOOTH / STEPS | lines between the points, or stairs |
| FROM, TO | the part of the knob's way that is used. FROM can be above TO |
| 1/4 to 32 BARS | how long once through is |

When the curve stops, the knob goes back to where it was. Your session keeps the knob's own value, not the curve's.

### SOURCE

![A source](images/ton4ble-source.png)

A source is something you already have: a voice of the piano roll, a 1601, SCHALTWERK, HIVE or DARK TIME, the sequencer
of a POLY synth or a chip, a 303, the MC-202, the steps of an ACID synth, or a tab on the DRUMS page. **Once a clip has it, it is only heard while that
clip plays.** Delete the clip and it plays always, as before.

You go on writing it on its own page. It runs with the transport, so it comes in at the place where it is then, not
at its first step.

MAKE IT A CLIP OF NOTES copies the pattern into the clip, for the piano roll and the POLY and CHIP sequencers. The clip
is then on its own. From a long roll it takes the first 64 steps.

## Songs

A song is the clips you started, with their places in time. There are eight.

**To record one:** tap REC. It waits for the next bar, or for your first clip when nothing plays. Start and stop
clips and sets as you like. Tap REC again: it ends with the bar. Stopping the transport ends it too. The recording goes into the
first empty song; when all eight are full, it replaces the one shown.

**To play it:** PLAY SONG. ROUND repeats it, ONCE stops at its end. You can still start clips by hand while it plays:
your clip keeps its column until the song's next one there. With REC on, that makes a new song out of the old one.

![A song](images/ton4ble-song.png)

The SONG page shows it as a timeline, a lane for each column:

| Do this | and |
|---|---|
| drag a clip | it moves, by bars. When 8 bars or fewer are shown, by beats |
| drag its right end | it gets longer or shorter |
| tap an empty place | puts a clip there: the one open on the CLIPS page when it is of that column, else the one that plays, else the column's first |
| CLIP OF SET 2 | another clip of the column for the chosen one |
| tap the bar numbers | plays the song from there |
| BARS | the song's length |
| SEE, FROM BAR | how much you see |
| UNDO | takes back the last changes, one by one |

The song uses the clips themselves: change a clip and it changes everywhere in the song.

## Tips

- Give each row a part of the piece: intro, verse, break. Then jam with the SET buttons, with REC on.
- Put a CURVE on a filter beside the bass it belongs to, 8 bars long, and it opens with the same SET.
- Put your DRUMS tabs into SOURCE clips to use kits you already have. The groove and the locks stay.
- THEN NEXT with AFTER 3 and a fill under it: a fill in every fourth bar.
- Set ON 1/4 for drops and stutters, and back to 1 BAR for the changes.

More: [the engine behind it](../brain/ton4ble.md), [chip.md](chip.md), [notes.md](notes.md).
