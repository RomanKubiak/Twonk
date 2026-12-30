# The note sequencers (NOTES)

The NOTES page has a tab for each source of notes: the [piano roll](roll.md), and any number of ARP 1601s,
Doepfer Schaltwerks, HIVEs and Doepfer Dark Times. `+ ADD` puts another on the page, `REMOVE`
(tapped twice) takes the one shown off it. A new session has only
the roll: the others are cells, and none runs until it is added. What is on the page, and what each holds, is saved with the session.

Each is numbered (`HIVE 2`), and its parameters with it (`hive.2.…`, `darktime.2.…`,
`seq1601.2.a`), so the MOD matrix reaches every one.

## KEYS: played from a MIDI keyboard

The `KEYS` row under a sequencer puts it under a keyboard, for jamming. With it OFF the sequencer
runs with the transport, as before. Otherwise it plays only what a key has started, in time with
the transport, which has to run; keys struck before it does start with it.

| | |
|---|---|
| GATE / LATCH / ONCE | It plays while the key is held; until the same key is struck again; one time through. |
| AT ONCE, 1/16 ... 2 BARS | The boundary a start waits for. A key a little late (a quarter of the boundary, a 16th at most) still starts on the one just gone, and what it missed is caught up. |
| RESTART / RUN ON | From the first step, or where it would be by now. |
| ONE FOR ALL / A KEY EACH | One key starts all of it; or each lane has its own, from the key shown up: a HIVE's octagons, a Schaltwerk's tracks, the rows of a 1601 or a Dark Time. A HIVE starts out with A KEY EACH. |
| TRANSPOSE, 0 = C4 | The notes move by the key's distance from the one shown. ONE FOR ALL: the key that starts it, and any key after it, without starting it again. A KEY EACH: the keys that are no lane's. |
| ANY CH / CH 1-16 | The MIDI channel it hears. |
| THIS PAGE / EVERY PAGE | It hears the keyboard while its tab is shown, or always, so that several can be played at once, on keys or channels of their own. |

The lamps are the lanes: blinking while they wait for their boundary, lit while they play. While
KEYS is on and the tab is shown, the keyboard plays no engine directly. A Schaltwerk's START need
not be pressed: a key does.

While a sequencer is being [recorded](recording.md) it runs with the transport, and the keys are
its notes.

## Each is a cell

A sequencer is a process of its own ([cells](cells.md)): `seq1601`, `schaltwerk`, `hive`,
`darktime`. CONFIG's list of cells shows them, and restarts them.

- The core has each sequencer as one block of plain memory (`Keyed<T>`, `KeyTrigger.hpp`): what the
  panel edits, where it stands on the transport, its keys and the notes it holds.
- Once a frame the core copies that block to the cell with the stretch of the transport to play
  (`SeqWindow`), and wakes all the cells. Each plays it (`playWindow`) and writes back the events and
  the block. The core takes them, waiting 4 ms at most for all of them, and plays the events on
  their audio frames (`SeqCell.hpp`, `cell/Sequencer.hpp`).
- A cell that is late costs nothing: the core plays that stretch itself, the same code on the same
  block. One that crashes has its notes let go of, and is silent until it is up again.
- A Schaltwerk's patterns and songs (150 kB) go to its cell only when they have changed.

To make another sequencer a cell: a trivially copyable class with the members `playWindow` names, a
`main.cpp` with `TWONK_SEQUENCER_CELL(Type, "name")`, a `twonk_cell` line, and a `CellSource` in
`NoteSources.cpp`.

## In a session

`source <kind> <number>` for each on the page, then a line for each thing it holds:

    source 1601 1
    source 1601 1 row 0 9 0 36 24 0.5 ...
    source 1601 1 keys 2 5 0 0 1 60 36 0 0

Schaltwerk 1's memory is also kept between sessions, as the hardware's is (`schaltwerk.json`).

Tests: `make run-test_keytrigger run-test_seqcell` in `brain/test`.

## The POLY and the CHIP page's sequencer

Every synth of the POLY page and every chip of the CHIP page has a sequencer of its own under its panel (`SEQUENCER`, at the right of the tabs; `KEYS` is
the keyboard; the lit one touched again gives the panel the whole page). It is not one of the NOTES page's cells: it runs in
the core ([PolySeq.hpp](../../brain/src/POLY/PolySeq.hpp), its panel
[PolySeqView.cpp](../../brain/src/POLY/PolySeqView.cpp)). In a session they are the lines `polyseq N` and
`chipseq N`. `FULL` gives it the page, with the row to
[record](recording.md) a MIDI keyboard.

It has four lanes, a note of a chord on each, and up to 64 steps. A note is a bar as long as it sounds: 1 step to all 64.

**To write**

1. Touch a step's number, or drag along the numbers over as many steps as the notes are to last.
2. Touch the keys below: they are heard, and are on the step. A key touched again comes out. Up to four at once.
3. With `NEXT` lit, letting go of the keys goes on to the steps after it: chord after chord, each as long as the first.

| | |
|---|---|
| a bar's end (the two strokes) dragged | longer or shorter, over the next steps too: where the next note on its lane is in the way, it goes to a lane with room |
| a bar's middle dragged | the note earlier or later |
| LINK | both of these do it to all the notes that start together |
| LASTS - + | the same without dragging: the chosen steps, and the notes on them |
| ONE KEY, MAJOR, MINOR, SEVENTH ... | a key writes (and plays) the whole chord, INV turns it over; the same again takes it off |
| VEL | how hard the step's notes are struck, and the next ones written |
| -12 -1 +1 +12 | the chosen steps' notes, transposed |
| DELETE, COPY, PASTE | the chosen steps. PASTE goes on behind what it put, to paste again |
| X2 | the pattern once more behind itself |
| CLEAR | everything, touched twice |
| UNDO | the last 32 changes, one by one |
| WRITE / LISTEN | LISTEN: the keys only play |

**To play**

| | |
|---|---|
| PLAY | lit, it plays |
| TRANSPORT / ALWAYS | with the transport only; or also while that stands, at the tempo, from its first step |
| 1/16 ... | what a step is: 4/1 to 1/64T, as the [arpeggiator's](arp.md) |
| - 16 STEPS + | the length: a step at a time, or touched 16, 32, 48, 64 |
| SEE 16, 1 OF 2, FOLLOW | how many steps are shown, which, and whether they go along with what plays |
| FORWARD, BACK, PINGPONG, RANDOM | the way through. Backwards a note is met at its end, and still lasts its length |
| GATE | how much of its last step a note sounds; FULL: up to the next one |

The steps are counted on the transport from its start, so a pattern switched on in the middle falls in at its place in the
bar. A note made shorter, moved or deleted while it sounds ends there and then; STOP, a jump and another step length let
go of everything.

In a session it is a line `polyseq N` with its settings and `notes=lane:step:pitch:length:velocity,...` (steps from 0);
one at its defaults is not written. `make test_polyseq` tests it.
