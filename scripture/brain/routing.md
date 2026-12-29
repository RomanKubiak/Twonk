# ROUTING

MIX > ROUTING is where signals and notes are patched: two pages, AUDIO and MIDI, of jacks and cables. Drag
from one jack to another, from either end; while a cable is held, the jacks that take it are ringed. A tap
on a patched jack takes its cable out. Only what is loaded is listed.

## AUDIO

| Column | Jacks |
|---|---|
| Strips | every mixer strip in use, to MASTER or an output |
| EFFECTS | an insert with a **sidechain** (COMP, 2K2M, COMP3630, SHER, PS-101, METASONIX...): the strip it listens to. An **EXTERNAL**: the output it sends to and the input it comes back on. The [99€ rack](cells/modular.md)'s **IN A to D**: the strip each hears |
| MASTER, TASCAM, outputs | the master, the US-16x08's own routes, the line outs |

Patching a strip into a sidechain also turns the effect's own switch to it (SIDECHAIN or ENV FROM to
EXTERNAL). Taking the cable out leaves the detector with silence.

## MIDI

| Column | Jacks |
|---|---|
| Sources | the MIDI inputs, each lane of the NOTES devices, the roll's voices, the MIDI tracks, the 303s, the 99€ rack's CV > MIDI |
| EFFECTS | the inserts that take notes (VACMOD, RESONATOR, SHER, JD-990) or control changes (DELAY, RIOT, ENDLESS) |
| Destinations | the instruments there are: outboard, CHIP slots in use, the synths of ACID and POLY, the 99€ rack, the enabled devices |

A destination with several voices (ODDY, EVO, the 303s, CHIP, DRUMS, 99€) asks which one.

Each effect that takes notes, or control changes for its knobs, has a line of its own, FX 1 to FX 16 (`<slot>.<key>.midi.line`, given by
`CellRack::giveLines` when the effect is put in, kept by the session). The line is a MIDI destination and a
target of the sequencers, named after the effect ("FX 3 RESONATOR"), so notes reach that one effect whatever
channel they are on. The names are in [FxLines.hpp](../../brain/src/CELLS/FxLines.hpp). The old VACMOD destination, now
ALL FX, still plays every effect at once in sessions that use it; no list offers it.

Presets leave out where an insert's sidechain and notes come from: that belongs to the session.

## Code

[RoutingView](../../brain/src/MIXER/RoutingView.hpp) draws and patches; `CellRack::ports` lists the effects;
[NoteRoutes](../../brain/src/NOTES/NoteRoutes.hpp) turns a sequencer's target into a jack and a voice;
[Synths](../../brain/src/CELLS/Synths.hpp) says which synths are there.
