# filter: the FILTER insert

[![Listen: FILTER, the ladder, its cutoff turned up and down](../../manual/sounds/fx-filter.avif)](../../manual/sounds/fx-filter.webm)

The FILTER insert type runs through this cell (see [cells.md](../cells.md)): five filter models
behind one MODEL choice, with the old LADDER's feedback loop round them (the output back to the
input, a 10 Hz DC blocker in the loop so it cannot lock up) and its dry/wet mix.

| MODEL | What | From |
|---|---|---|
| LADDER | JUCE 8's ladder filter (`juce::dsp::LadderFilter`) ported without the framework; LP12, LP24, HP12, HP24, BP12, BP24 | What the LADDER insert was, unchanged |
| POLIVOKS | The Polivoks synthesizer's filter: two programmable op amps as integrators; LP, BP, or the two mixed at equal power | Its circuit ([clarionut/Polivoks_filter](https://github.com/clarionut/Polivoks_filter), the original's filter as a Eurorack board), fitted to ngspice: below |
| SALLEN-KEY | A 2-pole low pass after the MS-20's second revision (OTA core, op amp buffers, a diode pair on the resonance) | [Fredemus/va-filter](https://github.com/Fredemus/va-filter) (GPL-3.0), ported from Rust |
| SVF | A 2-pole multimode after the EDP Wasp's: LP, HP, BP, NOTCH, BP NORM | va-filter, ported |
| TB-303 | The filter of the brain's own 303s: a low pass after the TB-303's diode ladder | [Open303](https://github.com/RobinSchmidt/Open303) (MIT), the submodule the 303s run on |

**Licence.** va-filter is GPL-3.0, so this cell program is too: like the geonkick and OpenRig
cells, it is a separate program the core runs, and its sources stay with it.

| Part | Where |
|---|---|
| The cell: the values, the models, the oversampling, the loop | [brain/src/MIXER/FILTER/main.cpp](../../../brain/src/MIXER/FILTER/main.cpp) |
| LADDER | [LadderFilter.hpp](../../../brain/src/MIXER/FILTER/LadderFilter.hpp), [LadderFilter.cpp](../../../brain/src/MIXER/FILTER/LadderFilter.cpp) |
| POLIVOKS | [Polivoks.hpp](../../../brain/src/MIXER/FILTER/Polivoks.hpp) |
| SALLEN-KEY, SVF, the half-band filters, the DC filter | [VaFilter.hpp](../../../brain/src/MIXER/FILTER/VaFilter.hpp), [VaFilter.cpp](../../../brain/src/MIXER/FILTER/VaFilter.cpp) |
| TB-303 | [Acid.hpp](../../../brain/src/MIXER/FILTER/Acid.hpp), over [third_party/open303](../../../brain/third_party/open303) |
| The panel: its rack strip and its full view | [panel.lua](../../../brain/src/MIXER/FILTER/panel.lua) |
| The POLIVOKS' circuit, and the fit against it | [brain/tools/polivoks/core.cir](../../../brain/tools/polivoks/core.cir), [fit.cpp](../../../brain/tools/polivoks/fit.cpp) |
| Tests | [test_filter.cpp](../../../brain/test/test_filter.cpp) (the models, the POLIVOKS against the circuit), [test_inserts_cell.cpp](../../../brain/test/test_inserts_cell.cpp) (the LADDER against its filter) |

## Values

They keep the LADDER's order and its key in the slot's ids (`ld`). The new ones come after, so a
session's values and the MOD page's routes (which go by index) land where they did. A session
with a LADDER opens as the FILTER on LADDER.

| Value | Group | What it does |
|---|---|---|
| MODE | FILTER | The LADDER's: LP12, LP24 (the default), HP12, HP24, BP12, BP24 |
| CUTOFF | FILTER | 20 Hz .. 20 kHz on a log scale. For POLIVOKS, kept within its pot's range, 5.2 Hz .. 10.4 kHz; for TB-303, 200 Hz .. 20 kHz |
| RESO | FILTER | Resonance. For POLIVOKS: its pot, from its top (a Q of one) to its foot, where it screams |
| DRIVE | DRIVE | The input's level: LADDER 1 .. 10; SALLEN-KEY and SVF va-filter's 0 .. 24 dB, TB-303 the same; POLIVOKS 0 .. 20 dB into the circuit, half of it taken back after |
| FEEDBACK | DRIVE | Output fed back to the input, up to 1.2 |
| MIX | OUT | The wet share |
| MODEL | FILTER | LADDER, POLIVOKS, SALLEN-KEY, SVF, TB-303. A change starts the filter from silence |
| SVF MODE | FILTER | The SVF's: LP, HP, BP, NOTCH, BP NORM |
| OUTPUT | FILTER | The POLIVOKS': LP, BP, MIX |
| LP > BP | FILTER | The POLIVOKS' MIX between LP and BP, at equal power |

The panel ([the rack strips](../cells.md#the-rack-strips)) draws the response of the chosen model, and
shows only what it uses: MODE for LADDER, OUTPUT (and LP > BP on MIX) for POLIVOKS, SVF MODE for SVF.

**Smoothing.** The LADDER smooths CUTOFF and RESO itself (50 ms). For the other models the cell
glides them over 20 ms, CUTOFF on a log scale, and works out the models' settings every eighth
frame while they move. So a value moved by modulation, which comes once a block, glides rather
than steps.

**Mono.** A mono block runs the filter once. The second channel takes over the first's state when
the signal turns stereo.

**The models after the LADDER.** They run at twice the rate, behind va-filter's DC filter, through its
8th-order steep polyphase half-band filters, as va-filter runs them below 88.2 kHz.

**Levels.** va-filter's SVF gives its LP and BP at -6 dB and its HP at -14 dB, the circuit's
gains. The cell makes those up, so a change of model or mode keeps the level; NOTCH and BP NORM
are at 0 dB already. Each model but the TB-303, whose knee is soft, passes
within 0.2 dB at 100 Hz (`test_filter`).

## POLIVOKS: from the circuit, through ngspice

**The circuit.**
- Two K140UD12 programmable op amps (uA776 copies) run open loop as integrators. Each one's input
  pair turns the voltage at its input divider (47k into 1k) into a current, which charges its
  compensation capacitor.
- A transistor's exponential converter sets both op amps' programming currents, which sets both
  the rate and the slew limit.
- The integrators therefore pass through the pair's tanh, linear over only a few volts at the
  inputs. The louder the input, the slower they slew: that is the Polivoks sound.
- U2A, inverting, takes the input, the LP output and the resonance pot's wiper on BP. Its output is
  BP; U3A integrates BP into LP.

**The model** (`polivoks::Filter`):

    d bp / dt = -w1 A1 tanh((in + lp + rho bp) / A1)
    d lp / dt =  w2 A2 tanh(bp / A2)

- **A1 and A2:** the pair's span (4 VT, two junctions a side, as in the 741-style input) over each
  divider: 5.2 V and 5.0 V.
- **w1 and w2:** the two dividers put the integrators 4% apart in rate.
- **rho:** the pot's wiper through R9, with the pot's own resistance.
- **The rails:** both outputs stop at ±10.95 V.
- **Solving:** trapezoidal, each tanh taken as a gain at the last estimate (Mystran's fixed pivot),
  twice a sample.
- **Volts:** a full-scale sample is 5 V into the circuit at DRIVE 0.

**The simulation.** [core.cir](../../../brain/tools/polivoks/core.cir) is the board's filter as
`kicad-cli` exported the schematic, made runnable:
- the exponential converter's 2N3904 with the Fairchild card;
- each MC1776 as its input stage at transistor level (2N3904 Darlington pairs: the 741-style
  composite input's two junctions a side), with its tail mirrored from ISET out of pin 8, a 30 pF
  compensation capacitor, the data sheet's open-loop gain of 200k at any ISET, and rail clamps.

There is no published SPICE model of the 776. Like the KT315 cards behind the Laika and PIF
([SovietParts.hpp](../../../brain/src/ACID/SovietParts.hpp)), this one is made from the data
sheet's structure and figures, not measured.

[fit.cpp](../../../brain/tools/polivoks/fit.cpp) runs ngspice and the model on the same inputs
at 96 kHz.

**What the circuit says:**
- **Cutoff:** FRQ 3 V 35 Hz, 6 V 229 Hz, 9 V 1.57 kHz, 12 V 10.4 kHz: about 0.9 octave a volt.
  The pot's foot extrapolates to 5.2 Hz, which is where CUTOFF stops.
- **Distortion:** sines of 0.5 to 10 V at four resonances and three cutoffs, LP and BP, harmonics
  1 to 5.
  - The model, with the pair's span left at the theory's 4 VT, gets the fundamental within 0.3 dB
    everywhere.
  - The 3rd harmonic is within 2 dB where it matters (-40 dB at 10 V) and within 3 dB some 70 dB
    down.
  - Sweeping the span, the best fit is at 0.100 V against the theory's 0.1034 V, so the theory
    stays.
- **Self-oscillation:** with the pot at its foot, the circuit climbs to the rails and slews, a
  triangle at about half the cutoff: 116 Hz at FRQ 6, 801 Hz at 9, 2.86 kHz at 11, all at 10.9
  to 11.0 V.
  - It starts before the foot: at reso 0.966 at 229 Hz, 0.940 at 1.57 kHz and 0.921 at 5.5 kHz.
    The op amps' input pairs, their inner transistors on nanoamps, fall behind, the more so the
    higher the filter is tuned.
  - The model has that as negative damping, `Circuit::lag(hz)`, fitted to those three onsets.
  - With it, the model oscillates at 122, 837 and 3048 Hz (4 to 7% sharp) at 10.95 V.
- **ngspice in the cell:** no. This circuit simulates 6x slower than real time on the server's
  Xeon. ngspice is the reference the model was fitted to and is checked against
  (`test_filter` keeps the figures above).

**Its level.** The scream is the circuit's: the rails are about 2.2 times a full-scale input. It
is louder than what goes in, as on the instrument; turn MIX or the strip down for it.

To run the fit again (on 192.168.41.1, where ngspice is):

    cd brain/tools/polivoks && g++ -O2 -std=c++20 -I../../src/MIXER/FILTER -o /tmp/pvfit fit.cpp && /tmp/pvfit
    /tmp/pvfit --sweep    # the pair's span against the error

## SALLEN-KEY and SVF: va-filter

The port takes va-filter's "fast" models (`SallenKeyCoreFast`, `SvfCoreFast`) with their numbers
unchanged:
- their generalised DK method: a linear state update, the nonlinear elements (op amps as tanh,
  diodes as Shockley's equation) found by Newton's method from the last sample's solution, and a
  homotopy when Newton fails;
- its cheap tanh;
- its DC filter and half-band filters.

The only change: the homotopy's search is capped at 64 rounds, so a sample can never take
unbounded time on the audio thread. va-filter's loop has no bound.

**What they cost.** On the server's 2012 Xeon, one stereo instance at 48 kHz (96 kHz inside):

| Model | Share of a core |
|---|---|
| SVF | 5 to 10% |
| SALLEN-KEY | 4 to 7% |
| POLIVOKS | 4 to 5% |

They cost more when driven hard. A mono signal halves it.

## TB-303: Open303's

`rosic::TeeBeeFilter`, the class the brain's 303s play ([Tb303.cpp](../../../brain/src/ACID/TB303/Tb303.cpp)),
from the same submodule and run as Open303 runs it: its `TB_303` mode (four coupled stages, after
the diode ladder), the 150 Hz high pass in the resonance's path, four times the sample rate.

- **The slope** is the 303's, usually called 18 dB an octave. The four stages load each other, so
  the knee is soft and the slope grows: with CUTOFF at 1 kHz and RESO at 0, 14 dB from 1 to 2 kHz,
  19 dB from 2 to 4 kHz, 22 dB from 4 to 8 kHz. 100 Hz is already 3 dB down.
- **The bass** drops as RESO goes up, as on the 303: nothing is made up for it.
- **CUTOFF** stops at 200 Hz, as the class does.
- **RESO** is the 303's knob, 0 .. 100%.
- **The level:** the filter passes at +6 dB; the cell takes that back.
- **DRIVE** is the cell's: 0 .. 24 dB into a tanh in front of the filter, which itself is linear.
  The tanh also bounds the FEEDBACK loop, which the 303 has not got.

## Meters

`in` and `out`: the peaks of both channels since the core last took them.

## The tests

`test_filter`:
- the POLIVOKS model against the circuit's figures from the fit;
- in the cell: every model's pass and stop bands, the SVF's HP, the POLIVOKS oscillating, the
  TB-303 against the 303s' filter, every model and resonance driven hard with the loop
  fed back (finite, bounded), and a mono block staying mono.

`test_inserts_cell` checks the LADDER model sample for sample against `ladder::LadderFilter`.
