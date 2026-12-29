# The piano roll (NOTES > ROLL)

Two voices, each with a roll of up to 256 steps, its own MIDI OUT, channel, mute and UNDO/REDO. A note
sits anywhere between the steps (96 parts to a step). The edit tools preview on the notes and say
KEEP or CANCEL.

## By hand

| Touch | |
|---|---|
| Tap / drag on an empty place (DRAW) | A note; a drag makes it as long. |
| Drag a note | Moves it, and every chosen note with it. |
| Drag its end | Makes it longer or shorter. |
| Hold a note | Its options. |
| Double tap a note (DRAW) | Deletes it. |
| Two fingers | Move the roll; pinched, they zoom it, each axis apart. |
| Drag the bar above the ruler | Moves along the roll. |
| Drag the ruler | Chooses the notes of a region. |

FOLLOW keeps the playing step in sight and switches itself off when you move the roll. SEE ALL shows
everything.

| Tool | |
|---|---|
| DRAW | As above. |
| SELECT | A box around the notes. They are then deleted, copied, repeated, transposed or dragged together. |
| LINE | A drag draws a row of notes on one pitch. |
| ERASE | Deletes every note the finger goes over. |
| LEGATO | Each note lasts to the next. |

The tools below work on the chosen notes, or on all when none is.

| Tool | |
|---|---|
| QUANTIZE | To a grid, by a strength, with swing; the starts, the ends or both. |
| HUMANIZE | Loosens time, velocity and length. DICE throws again. |
| GROOVE: FEEL | The accents and the time of one of the drum page's grooves, on the notes there are. |
| GROOVE: NEW PART | A new part out of the chosen notes' pitches, on that groove. |
| CHOP | One note into many: on a groove, speeding up or slowing down, louder or softer, climbing, some left out. WALK ITS SOUND lets each piece play the next part of the note's linked sound. |

## The lane

LANE shows a bar for each note: its velocity, or the value of an event. Draw across it. `<` and `>`
choose what it shows; `+ EVENT` adds one.

## Events on a note

Hold a note, `+ LINK AN EVENT`: any parameter of what is loaded, found by its path
([modulation.md](modulation.md)), the pitch bend, the pressure or a
controller number. It is set where the note starts. At the note's end a parameter goes back, unless a
hand has turned it meanwhile, and so do the bend and the pressure; a controller keeps its value.
A session saves the parameter's own value, not the note's.

## A loop or a sample on a note

Hold a note, `+ LINK A LOOP OR A SAMPLE`: a loop of one of the LOOP page's racks, or a sound of a
sample pack.

| | |
|---|---|
| GATE / ONE SHOT / TOGGLE | It sounds while the note does; to its end; or from one such note to the next. |
| A, D, SUST, REL | Its own envelope. |
| LOOP / IN TIME / BY KEY | Round and round; a loop at the tempo; tuned by the note's pitch. |
| + NOTE / NO NOTE | The note plays the MIDI OUT too, or the sound alone. |
| STRIP | The loop rack's strip in the mixer it goes through. |

## The slicer

With the voice's MIDI OUT on SLICER the rows are its slices, with their waves at the left and in the
notes. Give it a sample on the LOOP page first.

## In the code

| | |
|---|---|
| `SynthPattern` | The notes, their events and their sound. |
| `SynthPlayer` | Plays them on the audio clock, ahead of time. |
| `RollNotes` | Sends them out: MIDI, `NoteLinks` (parameters, set and given back), `NoteSampler` (the sounds, on the audio thread). |
| `RollTools` | Quantize, humanize, groove, chop, legato: functions without state. |
| `RollView` | The page. |

A session has `notex`, `noteevent` and `notesound` lines; a note on the grid is still a `note` line, and
older sessions load. Test: `make run-test_roll run-test_synth` in `brain/test`. Pictures:
`TWONK_ROLL_DEMO=lane|options|sound|quantize|humanize|groove|chop|event`, and `TWONK_DRAG`, where `&`
adds a second finger (`x,y>x,y&x2,y2>x2,y2`).
