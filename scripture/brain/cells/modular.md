# modular: the 99€ page's rack

[![Listen: ACID BOX, a saw, a filter, an envelope and their cables](../../manual/sounds/rack99-acid.avif)](../../manual/sounds/rack99-acid.webm)

[![Listen: STRING IN A HALL, noise in a bucket brigade, and a reverb](../../manual/sounds/rack99-string.avif)](../../manual/sounds/rack99-string.webm)

[![Listen: A BUG IN THE ROOM, a woggle bug wanders about, nobody plays](../../manual/sounds/rack99-bug.avif)](../../manual/sounds/rack99-bug.webm)

A Eurorack-like modular on a page of its own, **99€** (see [cells.md](../cells.md)). Modules stand side by side and are
patched with cables; a cable carries audio, CV, a gate, a trigger or a clock, all as volts. Any mixer strip can be sent
into it, its outputs are mixer strips, notes come in as CV and gates and go out again as notes.

| Part | Where |
|---|---|
| The program: the modules and the cables between them | [main.cpp](../../../brain/src/99E/MODULAR/main.cpp) |
| In which order they are computed, and how many samples at a time | [Run.hpp](../../../brain/src/99E/MODULAR/Run.hpp) |
| Modules that are folders | [Own.hpp](../../../brain/src/99E/MODULAR/Own.hpp), [examples/](../../../brain/src/99E/MODULAR/examples) |
| The modules there are, how values and lamps are laid out, a module's base class | [Rack.hpp](../../../brain/src/99E/MODULAR/Rack.hpp), [Describe.hpp](../../../brain/src/99E/MODULAR/Describe.hpp) |
| COLLIDE 4 | [Collide4.hpp](../../../brain/src/99E/MODULAR/Collide4.hpp) |
| BXR | [Bxr.hpp](../../../brain/src/99E/MODULAR/Bxr.hpp) |
| MIDI > CV | [MidiCv.hpp](../../../brain/src/99E/MODULAR/MidiCv.hpp) |
| VCO, VCF, ADSR, LFO, VCA, MIXER, FILTERS, BBD: written in Faust, and the C++ made of it | [faust/](../../../brain/src/99E/MODULAR/faust) |
| FV-1 | [Spin.hpp](../../../brain/src/99E/MODULAR/Spin.hpp); its programs [fv1/programs/](../../../brain/src/99E/MODULAR/fv1/programs), how they are read [Programs.hpp](../../../brain/src/99E/MODULAR/fv1/Programs.hpp), the chip's emulator [fv1/upstream/](../../../brain/src/99E/MODULAR/fv1/upstream) |
| BABY 10 | [Baby.hpp](../../../brain/src/99E/MODULAR/Baby.hpp) |
| ENVELATOR, BORG FILTERS, MIXOLATOR, WOGGLE BUG | [Wiard.hpp](../../../brain/src/99E/MODULAR/Wiard.hpp) |
| SEQUANTIZER, JAG | [WiardControl.hpp](../../../brain/src/99E/MODULAR/WiardControl.hpp) |
| CLASSIC VCO, WAVEFORM CITY, OMNI FILTER | [WiardVoice.hpp](../../../brain/src/99E/MODULAR/WiardVoice.hpp) |
| DECAY | [Decay.hpp](../../../brain/src/99E/MODULAR/Decay.hpp) |
| SCOPE | [Scope.hpp](../../../brain/src/99E/MODULAR/Scope.hpp) |
| FILTERS' models as they were published | [faustfilters/](../../../brain/src/99E/MODULAR/faust/faustfilters) |
| How a Faust program becomes a module, and a file of your own takes its place | [Faust.hpp](../../../brain/src/99E/MODULAR/Faust.hpp) |
| MULT, AUDIO I/O, CV > MIDI | [Utility.hpp](../../../brain/src/99E/MODULAR/Utility.hpp) |
| Filters, sine, clipping, doubling the rate, the 90 degree network | [Dsp.hpp](../../../brain/src/99E/MODULAR/Dsp.hpp) |
| The page; the factory's patches | [panel.lua](../../../brain/src/99E/MODULAR/panel.lua), [patches.lua](../../../brain/src/99E/MODULAR/patches.lua) |
| The core's side: the tab, the strips, the values outside the cell | [Rack99.hpp](../../../brain/src/99E/Rack99.hpp), [Rack99View.cpp](../../../brain/src/99E/Rack99View.cpp), `App::followRack`, `App::rackMidiOut`, `CellRack::addRack` |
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

There are two COLLIDE 4, two BXR, one BABY 10, two MIDI > CV, four MULT, one AUDIO I/O and one CV > MIDI to take from;
and for a subtractive synth three VCO, two VCF, three ADSR, two LFO, three VCA and two MIXER.
Two FV-1 are effects: reverbs, echoes, a pitch shifter and more. Two FILTERS have other models of filters, two SCOPE show what is in a cable, and two
DECAY give chance as a Geiger tube does. Of each of the nine blue modules after the Wiard 300 series there are two.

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

## The subtractive synth

Six modules written in [Faust](https://faust.grame.fr). The patches MONO SYNTH, ACID BOX, SYNC LEAD and BUBBLES are made of
them. Notes come from a MIDI > CV on UNISON: its CV 1 to V/OCT, its GATE 1 to the ADSRs.

| | In | Out | |
|---|---|---|---|
| **VCO** | V/OCT, FM, PWM, SYNC | SAW, PULSE, TRI, SINE, SUB (a square an octave down), ±5 V | 0 V at 8' is C2, as MIDI > CV has it. RANGE LOW is seven octaves down. FM is by octaves, or LINEAR down to standing still. SYNC is hard, on a rise past 1 V |
| **VCF** | IN, V/OCT, FM 1, FM 2, RES | LP 24, LP 12, BP, HP (24) | A four-pole ladder, 16 Hz to 16 kHz; it sings from four fifths of RESONANCE on, in tune with V/OCT. FM 1 and FM 2: up to an octave a volt, either way. RES: 10 V is the whole knob |
| **ADSR** | GATE, RETRIG | ENV 0 to 10 V, -ENV | 1 ms to 10 s. It starts from where it stands. RETRIG wants the gate up |
| **LFO** | RATE (1 V/octave), RESET | SINE, TRI, SAW, SQUARE, S&H, ±5 V, NOISE | 0.02 to 20 Hz, FAST 1 to 1000 Hz. WARP moves the top of TRI and SINE, and is the width of SQUARE. S&H takes a new value each round. NOISE is white and does not follow the rate |
| **VCA** | IN, CV, VEL | OUT | CV times VEL opens it, 10 V each is all the way; VEL counts as 10 V while nothing is in it. GAIN opens it without. EXP: the cube |
| **MIXER** | IN 1 to 4 | OUT, -OUT | For audio or CV. Clean up to 6 V, rounded off towards 10 V |

The oscillator's jumps and corners are smoothed (polyBLEP), those of a sync too: a saw at 3.5 kHz has what folds back 75 dB
down, a synced one at 440 Hz some 38 dB.

### FILTERS

Six models by Eric Tarr and Dario Sanfilippo, from [faustfilters](https://github.com/SpotlightKid/faustfilters). MODEL picks
one; only that one runs. The jacks and knobs are the VCF's.

| MODEL | | File |
|---|---|---|
| MOOG LADDER | low-pass, 24 dB | `moogladder.dsp` |
| MOOG HALF LADDER | low-pass, 12 dB, with an all-pass in its loop | `mooghalfladder.dsp` |
| DIODE LADDER | low-pass, 24 dB, its poles lean on each other: at the cutoff it is already well down | `diodeladder.dsp` |
| KORG 35 LOW-PASS, HIGH-PASS | those of the MS-10 and MS-20: 12 dB down above the cutoff, 6 dB down below it | `korg35lpf.dsp`, `korg35hpf.dsp` |
| OBERHEIM | state-variable, 12 dB: OUT is the low-pass, BP, HP and NOTCH are its other outputs (silent with the others) | `oberheim.dsp` |

- The equations are as published. The Moogs and Korgs are linear: what bends in them is ours, before the filter (DRIVE, up to
  24 dB) and after it (the supply, 12 V). For the same reason none sings by itself: RESONANCE stops just before, where they
  ring for long. The VCF does sing.
- The diode ladder has a clipper at its input that is 40 dB up. Here a 5 V wave just reaches it, and DRIVE turns it all up.
  With resonance it loses its lows, and gets quiet: up to 25 dB. Turn the VCA or the mixer up.
- The Oberheim bends inside its loop, a little at every sample, and a loud signal so eats its resonance, at a low cutoff the
  most. It is fed 12 dB lower than it could be, and DRIVE brings that back.

### BBD

A bucket-brigade delay after Doepfer's [A-188-1](https://doepfer.de/A1881.htm): flanger, echo, plucked strings, dirt. From
[its manual](https://doepfer.de/a100_man/A1881_man.pdf) are the controls, the scheme, the table of delays and the curve of
its clock; the program is ours. As with the real one nothing filters what goes in or comes out. Patches: PLUCKED STRING, BBD
FLANGER, DIRTY ECHO.

| | |
|---|---|
| **STAGES** | 128 to 4096: the chip. The delay is stages / clock |
| **DELAY CLOCK** | nine octaves up to 450 kHz (250 kHz for 2048 and 4096 stages). To the right the clock is faster, the delay shorter: 1024 stages go from 2.3 ms to 1.2 s |
| **CV 1**, **CV 2** | 1 V/octave of clock; CV 2 has a knob. Each has a switch: -, OFF, + |
| **CLOCK** | 1 V/OCT is true, for playing notes. AS BUILT is the real one's curve: 9 V down it is slower by another 2 octaves |
| **LEVEL** | of both INs together. A 5 V wave starts to bend at three quarters |
| **FEEDBACK** | sings by itself near the end of the knob. Its switch turns BBD over or off too, as on the real one |
| **MIX** | what went in, to the BBD; its switch: +, OFF, -. In the middle it is a comb |
| **CLK IN** | another clock, each rise past 1 V. Here a cable carries no more than 24 kHz |
| **FB IN** | the feedback's way in; BBD goes there while nothing is in it. For a VCA, a filter or another BBD in the loop |
| **CLK** | the clock, 0 and 5 V, up to 21 kHz; faster than that it is silent |
| **CV** | DELAY CLOCK, CV 1 and CV 2 added up, 0 to 9 V and beyond: for a filter that follows the clock (DIRTY ECHO), or for a second BBD: into its CV 1, with its DELAY CLOCK at 0, both run alike at any speed |

- The large number is the delay as it is now, CV and all; under it the clock. IT WHINES: below 40 kHz the BBD's own clock, half
  of it, can be heard, 60 dB down.
- **A plucked string**: a burst of noise in, much FEEDBACK, a note's CV in CV 1. With 512 stages and DELAY CLOCK at 15.3 ms
  (the knob as the patch has it) 0 V is C2. It is in tune within 3 cents from C3 up, C2 is 5 cents high. FEEDBACK is how long it rings.
- **A slow clock** is a low sample rate: 1024 stages at 12 kHz turn 5 kHz into 1 kHz. The buckets leak, a third is left after
  a second, and they hiss more the slower they go.
- Inside, the clock is a phase, with up to eight rounds to a sample, each put into the buckets where it falls between samples.
  Delays are those of the manual's table within 0.1 ms.

### A file of your own

Faust's logo at a module's top right says that it is a Faust program, and one that can be changed while it plays. It is dim
while the one built in plays, lit for yours, blinks while that is compiled, and is red if it has a mistake.

Put a file with the same name in the folder
`faust` beside `cells` (on the brain `~/twonk/faust`), and it is compiled and put in while the rack plays:

    mkdir -p ~/twonk/faust
    cp ~/twonk/cells/faust/vcf.dsp ~/twonk/faust/     # vco, vcf, adsr, lfo, vca, mixer, bbd, or a model of FILTERS
    nano ~/twonk/faust/vcf.dsp                         # each time it is saved, the rack takes it

- The foot then says COMPILING..., and FAUST: YOURS, for every module of that kind. Tap it to compare with the one built in.
- If there is a mistake in it the foot says where (LINE 14: SYNTAX ERROR), the whole message is in `journalctl -u twonk`, and
  what was there plays on. Take the file away, and the one built in is back.
- Inputs and outputs are the module's jacks in their order, in volts; they have to be as many. A slider with the id of a knob
  gets its value (the ids are in `faustPanel`, Faust.hpp). CLK IN and FB IN of BBD have -100 V while nothing is in them. The jacks and knobs themselves cannot be changed this way.
- It can import what is in `~/twonk/cells/faust`, as the models of FILTERS do with `filters.lib`.
- It wants the programs `faust` and `g++` on the brain (`apt install faust g++`). They run at the lowest priority, apart from
  the rack. Without them the modules built in play all the same.
- Outputs stop at ±12 V, and a program that gives no number is started afresh.

After a change to a `.dsp` in the repository run `brain/src/99E/MODULAR/faust/generate.sh`, and commit the header it makes too.

## BABY 10

A compact ten-step sequencer, CLOCK and RESET in, and CV, GATE, TRIG and EOC out. CLOCK advances the sequence:
without a cable it runs by itself at the CLOCK knob's speed (0.25 to 20 Hz); with a cable a rise past 2 V advances it. It runs 10 steps forward,
the one playing lit. The first clock plays step 1, and so does a RESET at once; EOC is a trigger as step 10 begins.
The ten step voltages are bipolar over ±5 V, and the gate is 5 ms high.

## The Wiard 300 series

Nine modules after Grant Richter's [Wiard 300 series](https://www.wiard.com/modular/300series/): controls, jacks, what is
connected inside and the voltages are those of the manuals. The circuits are not published, so what is inside is our own
reading of what the manuals say they do; none was compared with the hardware. They keep the originals' blue panel, white
print, serpent, knots and birds, with a bad signal's colour fringes over it. The birds' eyes follow the two halves' level.
There are two of each. Patches: TEN STEPS, VACTROL BONGOS, THE BORG SCREAM, A BUG IN THE ROOM, SUBURBAN LINE, ROUND THE
CLOCK, CHANCE IN TUNE.

![SUBURBAN LINE: a JAG clocks a SEQUANTIZER, which plays a WAVEFORM CITY through an OMNI FILTER](wiard.png)

**ENVELATOR** (GR-331): two generators of a straight rise and a straight fall, 0 to 10 V.

| | |
|---|---|
| **A**, **D** | how long each takes, 0.7 ms to 20 s |
| **AMOD**, **DMOD** | how much their jacks shorten it: all the way up, a volt is an octave faster |
| **AR / AD / CYCLE** | up while the gate is; up and down whatever the gate does; over and over by itself, up to 714 Hz, so also an LFO or an oscillator |
| **SQR** | 10 V while it rises or holds |
| **END** | a trigger as it gets down: into the other's GATE they take turns |
| **MIX**, **MIXMOD** | a crossfader between 1 and 2, or what is in MIX 1 and MIX 2. Both on one gate, 1 in AD and 2 in AR: an ADSR, its sustain at MIX |

**BORG FILTERS** (GR-352): two filters of 12 dB an octave whose cutoff is a vactrol's, up in 4 ms and down in about 80, and
an LFO for each.

| | |
|---|---|
| **FREQ**, **KEY**, **MOD** | the cutoff: 2.4 Hz to 10 kHz, an octave a volt from KEY, up to 1.2 from MOD |
| **PEAK** | all the way down a VCA: the light only makes it louder. Up to the middle a low-pass gate: quieter and duller at once. From the middle on resonance, and near the top it sings by itself |
| **TYPE** | from low-pass through band-pass to high-pass, and all between |
| **LFO**, **LOW / HIGH** | 0.01 Hz to 5 kHz, or 5 Hz to 10 kHz, ±4 V. FC moves it an octave a volt, so it is an oscillator too |
| **The joined jacks** | a multiple: one in, three out |

**MIXOLATOR** (GR-361): twice, two signals mixed (X1, X2) and a third (Y), handed from one output to the other by Z.

| | |
|---|---|
| **Z**, **ZMOD** | all the way up, X is on X+ and Y on Y+; all the way down they have changed places. The jack adds a tenth of the way a volt. With X alone it is a VCA at X+, a panner between X+ and Y+ |
| **LIN-LOG** | how Z opens: straight, or in decibels |
| **RING** | Z from -1 to 1 through nothing in the middle, instead: at Z 50 %, X times ZMOD |
| **X-**, **Y-** | the same upside down |

**WOGGLE BUG** (GR-371): two sources of uncertainty, after Buchla's 265.

| | |
|---|---|
| **LFO RATE**, **RATE** | the clock of all of it, 0.05 to 50 Hz, 5 Hz more a volt |
| **STEP** | a new voltage each clock, 0 to 10 V. CLOCK takes another clock |
| **CLUSTER** | all the way up, each step is near the last one |
| **SMOOTH** (jack) | wanders from 0 to 8 V. **SMOOTH** (knob): over how many octaves S.TONE goes with it, 1 to 6 |
| **WOGGLE** (jack) | the voltage of a loop that brings a second oscillator (W.TONE) to the first one's pitch. Each step throws it off, and it swings back. **WOGGLE** (knob) is that oscillator's range, **TIME** how slowly it swings; DIST throws it off too |
| **OUT** | S.TONE and W.TONE, one or the other but not both (XOR): burbles while the loop hunts. Its light B is dark when it has caught up |
| **CHILD 3**, **4** | the same of the two halves' smooth tones, and of their woggled ones |

**SEQUANTIZER** (GR-321): eight steps with a quantizer, a slide and a transposition.

| | |
|---|---|
| **1** to **8** | each step's voltage: 0 to 10 V at **10V**, and at **QUANT** the nearest of 16 semitones (0 to 15) |
| **SELECT**, **SEL** | without a clock, which step it stands on. With one, the order: 12345678, 21436587, 34127856, 43218765, 56781234, 65872143, 78563412 or 87654321. The jack goes through all of them in 10 V |
| **STEP**, **RST**, **RESET** | a clock takes it one on; back to the first step of the order, for as long as it is high |
| **GATE 1** to **8** | 10 V while it is on that step. In the hardware several can be joined in the multiple; here an input takes one cable, so use a MIXER |
| **SLIDE**, **SLD** | how slowly QUANT gets there, 2 ms to 1 s. With a cable in SLD, only while that is high: a step's own gate makes that step slide |
| **OCT+**, **OCT-**, **TRANS** | an octave up or down while they are high; any voltage added after the quantizer |

Its gates switch at 2 V.

**JAG** (311C, one side of it): a joystick, and what is between eight points round a circle.

| | |
|---|---|
| **The stick** | goes where it is dragged and stays there; tapped twice it is in the middle again. **X**, **Y**: its voltages, ±5 V or 0 to 10 V |
| **JAG X**, **JAG Y** | where on the circle, in the same voltages; the stick while nothing is in them |
| **1** to **8** | 10 V at that point, 7 V at its neighbours, nothing from a quarter of the circle away; 1 is at the foot and they go clockwise |
| **DOME**, **EDGE** | 10 V in the middle; 10 V at the edge |
| **LFO FREQ**, **SINE**, **COSINE** | 250 s to 66 Hz, ±6 V. Both into the JAG walk round the circle: change them over for the other way round, take two JAGs' for a Lissajous figure |
| **GATE** | the jack, or the LFO's cosine while nothing is in it, and the button. MOM: the button. LATCH: a press turns it on, the next one off. REP: the input while the button is down |
| **AND / OR** | the jumper at the back. At OR, REP lets the input through always and the button holds it on, and LATCH turns the input on and off |

**CLASSIC VCO** (GR-341): an oscillator with its envelope and VCA.

| | |
|---|---|
| **COARSE**, **FINE**, **LOW / HIGH** | ten octaves round middle C, or 0.1 to 20 Hz. At 30 %, where it begins, 0 V is C2 as everywhere in the rack |
| **1V/OCT**, **FC**, **FC1** | an octave a volt; FC1 as much of it as its knob says. **LIN**: linear, AC coupled |
| **SYNCH** | how much of a turn before its end listens to the other oscillator: soft low down, hard all the way up |
| **PULSE**, **PWM** | 10 to 90 %. AR ENV moves it while nothing is in PWM |
| **SINE**, **TRI**, **SAW**, **PULSE** | ±4 V |
| **RAND** | one of 64 voltages from 0 to 8 V, a new one with each pulse: noise when it is HIGH, chance in time when it is LOW |
| **ATTACK**, **RELEASE**, **AR ENV** | follow the GATE's voltage up and down: an envelope from a gate, an envelope follower from a sound |
| **VCA1**, **VCA2**, **VCA ENV**, **VOL** | PULSE and AR ENV while nothing is in them, so that a gate alone makes a note. VOL is how far it is open anyway |

**WAVEFORM CITY** (GR-342): the same oscillator, and 256 curves of 256 points in 16 banks. Its saw reads one out as a wave, or
WS IN sends any signal of ±5 V through it.

| | |
|---|---|
| **BANK**, **WAVE** | which one; the lamps show both in binary |
| **WAVE ENV**, **WAV ENV** | how far the jack, or AR ENV while nothing is in it, goes on from WAVE: all the way up 10 V are 16 waves |
| **10V / ±5V** | what WS OUT goes over |

| Bank | From wave 0 to 15 |
|---|---|
| 0 | sine, triangle, square, saw, the saw an octave up |
| 1 | single ones to step through, noise at the end |
| 2, 3, 4 | a sine into a square, into itself rectified, into a saw |
| 5 | the rectified sine into a square |
| 6, 7 | a double pulse getting narrower; 1 to 16 pulses in a turn |
| 8, 9, 10 | vowels and breath; strings; a piano getting duller |
| 11, 12, 13 | up to five harmonics added; one after the other; a resonant filter opening |
| 14 | the harmonics 1 to 16 |
| 15 | quantizers for WS IN, at 10V: ±5 V come out as five octaves of notes. Chromatic, major, harmonic and natural minor, Dorian, Phrygian, Lydian, minor, whole tones, the black keys, five chords, octaves |

The banks follow the list of the second EPROM. The original's data is not in it: the curves are computed when the rack starts, and speech,
strings and piano, which were recorded, are imitated with sines. They have 8 bits as there, except the quantizers.

**OMNI FILTER**: 24 dB an octave, and what kind of filter it is follows a voltage.

| | |
|---|---|
| **MODE** | low-pass 24 dB, band-pass 12, high-pass 24, all-pass, and all between. 10 V at the jack go through them all |
| **1-2 MIX**, **3-4 MIX** | the level of two inputs each |
| **COARSE**, **FINE**, **1V/OCT**, **F CONT 1**, **2**, **LINEAR** | the cutoff, 20 Hz to 20 kHz. F CONT 2 turns its voltage round left of the middle |
| **Q**, **Q MOD** | resonance; from about 85 % it sings by itself |
| **12 DB** | the milder slope of the same: low-pass, low-pass, high-pass, half the all-pass |
| **OFF / MIX** | adds what went in to the all-pass: a phaser, and OUT 2 has its notches elsewhere. In the other modes OUT 2 is OUT upside down |
| **+ / -** | turns round what goes into the filter, so that the phaser's notches and peaks change places |

There was no photograph of this one's panel, so where its jacks are is ours.

The titles are set in [Uncial Antiqua](https://fonts.google.com/specimen/Uncial+Antiqua) (Open Font License), kept as pixels
in panel.lua.

## FV-1

Digital effects, with the controls of Doepfer's [A-187-1](https://doepfer.de/a1871.htm): a display, a button up and one down,
bypass, four parameters each with a knob, a CV and its amount, stereo in and out. The effects are not Doepfer's. That module
has a signal processor of its own whose program is not published, so in its place there is Spin's FV-1, the reverb chip of
many pedals, in [an emulator](https://github.com/Roth-Amplification-Ltd/Spin-FV-1-Emulator) that runs the chip's real
programs. Patches: STRING IN A HALL, SHIMMER.

| | |
|---|---|
| **The display** | the program, and what its three pots and the clock are now, CV and all. Tap it for the list |
| **< EFFECT**, **EFFECT >** | the next one, through the built in ones and then your own |
| **BYPASS** | what goes in comes out |
| **The first three** | the chip's three pots. Each program says what they do |
| **CLOCK** | the chip's crystal: 32.8 kHz as it is usually, 8.2 to 65.5 kHz. A slower one makes every delay and room longer, and duller: nothing above half of it gets through |
| **AMOUNT**, **CV 1** to **4** | all the way up, 5 V are a knob's whole way; for CLOCK 1 V is an octave |
| **MIX** | what went in, to the effect |
| **IN 2** | the same as IN 1 while nothing is in it |

A signal of 8 V is the chip's full scale; above that it clips, as the chip does.

| Built in | |
|---|---|
| Ours | REVERB, ECHO, FLANGER, PITCH SHIFTER, DISTORTION, EQUALIZER, CHORUS AND DELAY, DELAY AND REVERB |
| The emulator's examples | 55 GALLON SAINT, LAST KNOWN COPY, GHOST SPRING, GRAVITY CLERK, COLD CASE, MUNICIPAL LUNG, REVERSE WITNESS, DATA FELON |

**Your own**: programs written for the FV-1 go into the folder `fv1` beside `cells` (on the brain `~/twonk/fv1`), and are
under YOUR OWN in the list two seconds later, and read again each time they are saved.

- `.spn` is SpinASM's text, `.bin` 512 bytes a program (a file of 4096 is a whole bank of eight), `.hex` the same as Intel HEX.
- A remark `; POT0 = decay` in a `.spn` names its pot (POT0 to POT2). Without one the display says POT 0.
- With a mistake in it a program is silent, and the display says where: LINE 12: ...
- Each file keeps its number, by which a session knows it, in `numbers.txt` there. Leave that be.

What to know:

- Nothing here was held against a real FV-1. The delays, the pitches and the levels of our programs were measured, and are right.
- The chip runs 128 instructions for each sample, used or not. Here the unused ones at a program's end are skipped: the sound is
  the same to the bit, and it costs that much less.
- `upstream` is unchanged, under the Mozilla Public License 2.0, and so are its eight examples. VERSION.txt says which version.
- After a change to a built in program run `brain/src/99E/MODULAR/fv1/generate.sh`, and commit `programs.inc` too.

## DECAY

A radioactive source before a Geiger tube: clicks by chance, a CV and six patterns out of the waits between them. The idea is
Nervous Squirrel's [Ore-Some Volts](https://www.nervoussquirrel.com/ore-some_volts.html), which has a real jar of uranium ore.
Its page tells how the CV is made and one of the six patterns; the other five, the sources that fade, the chains and all
inputs are ours.

**The model.** A nucleus does not age: n of them with a half-life T decay n ln2 / T times a second. So the wait for the next
is -ln(chance) over that rate, and the module goes from decay to decay, counting what is left. The chances are the kernel's
(`getrandom`), which on the brain stirs in the noise generator in the Pi's own chip.

| SOURCE | Half-life | |
|---|---|---|
| URANIUM ORE | billions of years | never fades |
| BARIUM-137M, FLUORINE-18, TECHNETIUM-99M | 2.55 min, 110 min, 6 h | fade |
| THORON CHAIN | 55.6 s, 0.145 s, 10.6 h | radon-220 > polonium-216 > lead-212: nearly every click of 1ST has one of 2ND soon after |
| RADON CHAIN | 27 min, 19.9 min, 164 us | lead-214 > bismuth-214 > polonium-214: 2ND comes up slowly; 3RD is so close after it that the tube misses a third |

- **SAMPLE**: a fresh one's decays a second, 0.1 to 10000. **DISTANCE**: contact to 30 cm; the tube sees the share a disc of
  2 cm would. **TIME** makes the half-lives 0.1 to 1000 times as fast: barium at X 1000 is a burst of 0.15 s.
- **REFILL** (the button, the jack, or by itself when a hundredth is left: WHEN SPENT) puts in a fresh sample. So does turning
  SAMPLE, TIME or SOURCE.
- **BACKGROUND**: the room's own 0.3 clicks a second. After each click the tube is blind for 0.1 ms, so it never gives more
  than 10000 a second; at that it is noise.
- **CV**: where the middle one of the last three clicks is between the other two, times RANGE, plus OFFSET, through GLIDE. Every
  voltage of the range is as likely as any other, however fast it clicks. Two in a row share a wait: high is often followed
  by low.
- **LSM to SML**: which of the last three waits was the longest, middle and shortest. LSM is a long pause, then a short one,
  then one between. Each comes a sixth of the time. TRIGGERS of 20 ms, or GATES: the last one stays up, so one always is.
- **CLICK** (2 ms), **1ST, 2ND, 3RD** (which of a chain's it was), **LEFT** (10 V fresh, 5 V after a half-life). Pulses are 8 V.
- **CLOSER**: 10 V bring it from 30 cm to contact.
- **CLICKS**: with a cable here the source is off and these are the clicks, over 1 V. A real Geiger counter with an audio output,
  through a mixer strip and AUDIO I/O, makes the CV and the patterns of real decays.

## SCOPE

Two channels on a screen of ten divisions by eight, 0.1 ms to 1 s and 0.1 to 10 V a division. Under it each channel's height
(what is on the screen) and its frequency.

- **TRIGGER**: the sweep starts as CH 1, CH 2 or EXT goes through LEVEL, RISING or FALLING; the mark at the left is the level.
  If nothing does for a while it sweeps all the same. FREE does not wait.
- What is faster than the screen shows as a band from the least to the most: no spike is lost. Quicker than the samples it is
  a line between them.
- **VIEW** X-Y draws CH 2 over CH 1. **SWEEP** HOLD keeps what is there. A slow sweep is drawn as it goes.
- An output feeds as many inputs as wanted, so patching the scope in changes nothing. It costs next to nothing.

The cell keeps the sweeps (`cell::Trace`, ABI 18), the panel reads them with `trace.get`.

## Another module

**[A folder](modular-folder.md)** on the brain with a Faust program and, if you like, a panel in Lua is a module: the brain compiles it itself.
To build one into the rack:
[modular-module.md](modular-module.md) is the guide: in C++ or in Faust, its panel in Lua, tests, onto the brain, with a complete
example of each.

- What there is stays where it is in `kinds` and `list` (Rack.hpp), new ones go to the end: a session keeps a cable as its
  output's number (16 to a module, in the list's order).
- A module's `.at` is its place: 25 x (row - 1) + its number in the row, from 1; 0 is not there.
- The limits: 1536 values (1096 are taken) and 640 meters (523) a cell; the core can modulate the first 64 values, which are the
  modules' knobs in the order of `list`: up to the first ADSR's DECAY.

## What it costs

On the brain (Pi 4 at 2.1 GHz), with AUDIO I/O and MIDI > CV in the rack: 6.4 % of a core with one COLLIDE 4 patched as a
frequency shifter with MAG and PHASE in use, 10 % with two. All 64 there are, each heard, are 61 %. Modules that are not in the rack cost nothing, nor do outputs
nobody listens to. An FV-1 is 3.4 to 5.6 % by its program, up to 9.4 % with CLOCK at its fastest. An ENVELATOR is 2.7 %, a BORG FILTERS 6.3, a MIXOLATOR 2.6, a WOGGLE BUG 4.0,
a SEQUANTIZER 2.4, a JAG 2.6, a CLASSIC VCO or a WAVEFORM CITY 2.9 and an OMNI FILTER 4.6, AUDIO I/O with it. The core waits for the cell within its block, so the rack's strips are not late. `test_modular` prints
the cost where it runs.

**How it is computed** (Run.hpp). The cables give the order: a module comes after those it hears, whatever their places are. It is computed
32 samples at a time, so that the processor stays with one module's code and memory. Modules in a ring of cables (feedback) take turns
every sample instead, and the ring is one sample late in one place. A cable costs no time anywhere else.

**Not a process or a thread for each module.** A process each would make every cable a block late, and feedback patches need one sample.
Threads would work for branches that do not hear each other, but there is too little to share out: a patch of the factory's is 4 to 12 %
of a core, a module mostly 1 to 6, and all of them at once 61. It was not built, and would be worth it for racks that come near a whole core. The rack as a whole is a process of its own, on whatever core is free.
