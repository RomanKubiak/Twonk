# modular: the 99€ page's rack

A Eurorack-like modular on a page of its own, **99€** (see [cells.md](../cells.md)). Modules stand side by side and are
patched with cables; a cable carries audio, CV, a gate, a trigger or a clock, all as volts. Any mixer strip can be sent
into it, its outputs are mixer strips, notes come in as CV and gates and go out again as notes.

| Part | Where |
|---|---|
| The program: runs the modules, sample by sample, with the cables between them | [main.cpp](../../../brain/cells/modular/main.cpp) |
| The modules there are, how values and lamps are laid out, a module's base class | [Rack.hpp](../../../brain/cells/modular/Rack.hpp), [Describe.hpp](../../../brain/cells/modular/Describe.hpp) |
| COLLIDE 4 | [Collide4.hpp](../../../brain/cells/modular/Collide4.hpp) |
| BXR | [Bxr.hpp](../../../brain/cells/modular/Bxr.hpp) |
| MIDI > CV | [MidiCv.hpp](../../../brain/cells/modular/MidiCv.hpp) |
| MULT, AUDIO I/O, CV > MIDI | [Utility.hpp](../../../brain/cells/modular/Utility.hpp) |
| Filters, sine, clipping, doubling the rate, the 90 degree network | [Dsp.hpp](../../../brain/cells/modular/Dsp.hpp) |
| The page; the factory's patches | [panel.lua](../../../brain/cells/modular/panel.lua), [patches.lua](../../../brain/cells/modular/patches.lua) |
| The core's side: the tab, the strips, the values outside the cell | [Rack99.hpp](../../../brain/include/Rack99.hpp), [Rack99View.cpp](../../../brain/src/Rack99View.cpp), `App::followRack`, `App::rackMidiOut`, `CellRack::addRack` |
| Tests | [test_modular.cpp](../../../brain/test/test_modular.cpp); the page's in [test_cellui.cpp](../../../brain/test/test_cellui.cpp), the core's side in [test_cellrack.cpp](../../../brain/test/test_cellrack.cpp) |

## Using it

- An empty project has no rack. SWITCH THE RACK ON starts it; POWER OFF (two taps) takes it away with its patch.
- **+ MODULE** adds one, at the end of the last row, or in a new row when that is full. There are up to four rows. Drag a
  module by its bar to any place in any row, or below the last one for a new row: a white line shows where it goes. `<` and
  `>` on the bar move it one place, and from the end of a row into the next. Tap its X twice to take it out.
- **Scrolling**: the bars at the right and at the foot, or drag an empty part of a panel. A cable or a module dragged to the
  edge takes the page along. **ZOOM** goes 1X (a row fills the page), 1.5X, 2X, 0.5X (two rows in sight).
- **Cables**: drag from jack to jack, from either end; or tap one jack, then the other. Pulling a patched input takes its
  plug along: let it go on another input, or nowhere to unplug it. Tapping a patched input offers UNPLUG at the top. An
  input takes one cable; an output feeds as many as wanted.
- A cable's colour is what its output is meant for: pink audio, blue CV, yellow gate, orange trigger, green clock. It is a
  hint: anything goes into anything. The cable is brighter the more volts there are, and an output's jack is red for
  positive, blue for negative. CABLES dims them, to reach what is under them.
- **PATCHES** has the factory's and your own (SAVE THIS ONE). One replaces the whole rack, but not which strips the
  inputs hear nor where CV > MIDI plays: those are the project's.
- **KEYS** opens a keyboard; it plays MIDI channel 1.

## The modules

There are two COLLIDE 4, two BXR, two MIDI > CV, four MULT, one AUDIO I/O and one CV > MIDI to take from.

**AUDIO I/O**, where the levels are matched. Full scale in the mixer (0 dBFS) is 10 V, so a module's usual ±5 V is
-6 dBFS. IN A to D each hear a mixer strip (picked here or in MIX > ROUTING; mono, one audio block late). OUT 1 to 4 are
stereo, and each is a mixer strip (99€ OUT 1...) while something is patched into it. One cable alone feeds both sides.
Every gain goes ±24 dB, all the way down is off. AC keeps back a steady voltage, DC lets it through.

**MIDI > CV**, after Doepfer's A-190-5: four CV (1 V/octave), four gates, four velocities (0 to 10 V).

| Mode | |
|---|---|
| POLY 4 | four voices in turn, a fifth note takes the oldest |
| MONO X4 | four channels from CHANNEL on, a voice each, the last key counts |
| POLY 2+2 | two channels, two voices each |
| UNISON | all four on the last key |
| DRUMS | four notes, each a 10 ms trigger on its gate; its velocity on CV and VEL |
| CTRL | four controllers as 0 to 10 V; the gate is up from the middle on |

Its MOD is a controller of choice, or the keyboard's pressure. CLOCK, RESET (a trigger as the transport starts) and RUN
come from the brain's transport. RETRIG drops the gate for that long when a key follows another without a gap. The notes
come from whatever is sent to it: the sequencers' targets 99€ 1 to 4 are its channels 1 to 4, and MIDI > ROUTING has
99€ as a destination for keyboards.

**MULT**: IN A to three outputs, IN B to three more; with nothing in IN B, A goes to all six.

**CV > MIDI**: a gate plays the CV beside it as a note to any of the brain's MIDI destinations, a channel each or all on
one; the velocity is VEL's cable or the knob. SENDS: CTRL sends the four CVs as controllers instead, a hundred a second at
most. The CV is read half a millisecond after the gate rises, so that it has settled.

## COLLIDE 4

Joranalogue and Hainbach's quadrature spectral computer: an input filter, a through-zero oscillator with sine and cosine,
and a lock-in amplifier's detector. The figures are the ones in [its manual](https://analoguehaven.com/joranalogue-audio-design/collide-4/manual.pdf),
and `test_modular` measures them: gains, corners, pitches, the slopes, FM through zero, which way it shifts, 18° a volt at PHASE.

It runs at twice the rate. The filter's feedback is solved with its saturation inside, clipping has its aliases
taken down, and the normalled connections inside the module have no delay.

What the manual leaves open, and how it is here:

- RESONANCE starts to sing at three quarters of the knob with WIDTH full up; narrower, it takes more, and at no width it
  never does.
- PING is a short spike into the filter as its input passes 3 V.
- The 90° network is a twelve-pole one, right from 15 Hz to 20 kHz: the unwanted side of a frequency shift is
  55 to 60 dB down.
- The trimmers inside are not there: everything is trimmed.

A cable costs up to a sample, and a module's two changes of rate some more: a signal that goes out and in again is about
75 µs late. This shows only as PHASE: with OSC I patched into IN+ it reads 18° at 700 Hz, not 0°.

## BXR

AI Synthesis's [AI250](https://aisynthesis.com/product/ai250-eurorack-bxr/), after the boxcar averagers of nuclear
laboratories: arithmetic on two signals. ARGUMENT combines A and B in one of nine ways, FUNCTION takes one of six of the
result, then DISTORTION, then DRY/WET against IN 1. A is IN 1, B is IN 2 or the module's own oscillator, SWAP changes them
over. The layout is the module's; tap a name round the two large knobs to go straight to it.

Its sound is made by a program whose source is not published. What is here follows
[its manual](https://docs.google.com/document/d/1kblNG3MpbBHaIrD37mtSRx6P6FGnrLO0sfO6wuWgwew/edit) for the arguments, the
functions, the shapes, the clocked LFO (firmware 1.3) and what each control does. The rest is our choice, and may differ
from the real one:

- The arithmetic is in volts: 3 V times 2 V over 10 is 0.6 V. Inputs, OUT and OSC stop at ±5 V; in between nothing does.
- 5 V into a CV input is a knob's whole way.
- -DX/DT is the difference between samples as at 48 kHz, so it is quiet for low notes; -DX/DT /100 needs the distortion.
- The oscillator goes from 16 Hz to 8.4 kHz by its knob, as LFO from 0.02 to 41 Hz. The product page speaks of 11 shapes,
  the manual lists 10; those ten are here.
- DISTORTION: a lopsided valve curve up to the middle, then a wave folder.
- GEIGER 1 fires the likelier the larger A times B is, GEIGER 2 the faster the ARGUMENT jumps: 5 V for 2 ms, by chance,
  at most some 140 a second.
- IN 2 LVL and OSC PITCH share a knob, as on the panel, but each keeps its own setting.
- As LFO, two gates in a row at PITCH are taken for a clock: the knob is then /16 to X16. Otherwise PITCH is 1 V/octave.

## Another module

1. A class after `rack::Module` (Rack.hpp) and its `Panel`: knobs, settings, inputs, outputs, with their ids.
2. Its kind and its places at the **end** of `kinds` and `list` in Rack.hpp: a session keeps a cable as its output's number
   (16 to a module, in the list's order), so nothing there may move.
3. A `case` in `RackCell`, `panelOf` in Describe.hpp, and in panel.lua its jacks (in the same order) and its body.
4. Its `.at` is its place: 25 x (row - 1) + its number in the row, from 1; 0 is not there.
5. Look at the limits: 512 values and 128 meters a cell; the core can modulate the first 64 values, which are the
   modules' knobs.

## What it costs

On the brain (Pi 4 at 2.1 GHz), with AUDIO I/O and MIDI > CV in the rack: 6.4 % of a core with one COLLIDE 4 patched as a
frequency shifter with MAG and PHASE in use, 10 % with two. Modules that are not in the rack cost nothing, nor do outputs
nobody listens to. The core waits for the cell within its block, so the rack's strips are not late. `test_modular` prints
the cost where it runs.
