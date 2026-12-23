# The note sequencers (NOTES)

The NOTES page has a tab for each source of notes: the piano roll, and any number of ARP 1601s,
Doepfer Schaltwerks, HIVEs and Doepfer Dark Times. `+ ADD` puts another on the page, `REMOVE`
(tapped twice) takes the one shown off it. A new session has only
the roll: the others are cells, and none runs until it is added. What is on the page, and what each holds, is saved with the session.

Each is numbered (`HIVE 2`), and its parameters with it (`hive.2.…`, `darktime.2.…`,
`seq1601.2.a`), so the MOD matrix and MIDI learn reach every one.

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

A sequencer is a process of its own ([cells](cells.md)): `cells/seq1601`, `schaltwerk`, `hive`,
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
