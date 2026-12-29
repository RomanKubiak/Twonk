# metasonix: the METASONIX insert

[![Listen: METASONIX, TX-2 Ream Scream](../../manual/sounds/fx-metasonix.avif)](../../manual/sounds/fx-metasonix.webm)

Four of Metasonix's vacuum-tube units in one insert cell, MODEL picking which. Each is its whole circuit, tubes
and all, solved sample by sample at twice the core's rate, from the schematics towmotor drew on
Modwiggler from Eric Barbour's drawings
([the thread](https://www.modwiggler.com/forum/viewtopic.php?t=235632); the drawings and photographs
are in `food/metasonix`, which is not in git).

| MODEL | The unit | Tubes | The knobs and switches |
|---|---|---|---|
| TX-1 | Vacuum Tube Agonizer, rev B (the verified drawing, with SUCKBASS) | 12AU6, 13Z10 | LEVEL, GRIND, STRANGLE, POUND, SUCKBASS |
| TX-2 | Butt Probe | 3 × 4BN6 (6BN6) | LEVEL, REAM, SCREW, FIST |
| TM-1 | Waveshaper / Ring Modulator | 6CY5, 6BQ7A, 6AR8 | LEVEL, PULSE TUNE, BEAM SCREEN, CARRIER TUNE, CARRIER LEVEL, RANGE |
| TM-7 | Scrotum Smasher (the drawing verified 10 May 2026) | 2 × 6AK5, 6BN6 | SCROTUM, MEGA SCROTUM, SCROTUM UP YA ASS, DOUBLE SCROTUM, SMASH |

Added for an insert:
- **INPUT.** The track's full scale is 1 V at the unit's input jack, times INPUT (±24 dB).
- **OUTPUT** and **MIX.**
- **B+.** The supply as a share of the unit's own: 0.6 to 1.2 of 100 V (TX-1), 120 V (TX-2) or 50 V (TM-1, TM-7).
- **CV JACK.** EMPTY, KNOB (CV, ±10 V) or SIDECHAIN (the slot's sidechain, 10 V at full scale).
- **The TM-1's CARRIER.** INTERNAL or SIDECHAIN.
- **OUTPUTS.** The unit's two jacks as left and right, or either one on both sides.

## Where

| Part | Where |
|---|---|
| The cell: the values, the 2× oversampling (a 31-tap half-band each way), knob glide, the model change (a 15 ms fade, the new board's operating point), an 8 Hz DC blocker, the output stage (1.5·tanh(x/1.5): a howling TX-2 makes tens of volts) | [brain/src/MIXER/METASONIX/main.cpp](../../../brain/src/MIXER/METASONIX/main.cpp) |
| The four netlists | [Boards.hpp](../../../brain/src/MIXER/METASONIX/Boards.hpp), [Boards.cpp](../../../brain/src/MIXER/METASONIX/Boards.cpp) |
| The circuit solver | [Net.hpp](../../../brain/src/MIXER/METASONIX/Net.hpp), [Net.cpp](../../../brain/src/MIXER/METASONIX/Net.cpp) |
| The tube models | [Tubes.hpp](../../../brain/src/MIXER/METASONIX/Tubes.hpp) |
| The panel: each model's front as a Soviet instrument plate with a glitch over it (Cyrillic in a 5×7 pixel font, the English under it), the models as push-keys, the insert's side in neon; its rack strip has the model and that model's knobs | [panel.lua](../../../brain/src/MIXER/METASONIX/panel.lua) |
| Presets (17) | [presets.txt](../../../brain/src/MIXER/METASONIX/presets.txt) |
| The fits against the datasheets; the check against ngspice | [brain/tools/metasonix/fit.cpp](../../../brain/tools/metasonix/fit.cpp), [check.cpp](../../../brain/tools/metasonix/check.cpp) |
| Tests | [test_metasonix.cpp](../../../brain/test/test_metasonix.cpp) |

## The solver (ms::Net)

The solver is a small modified-nodal-analysis circuit simulator:
- **Elements.** Nodes, driven sources, resistors, capacitors (trapezoidal), a neon lamp, and the tubes as nonlinear multi-pin current sources.
- **The neon** has hysteresis: it strikes at 68 V, holds at 56 V through 2 kΩ, and goes out under 60 µA.
- **Reduction.** The nodes no tube touches are eliminated once whenever a resistor or capacitor changes (Kron reduction). Newton then works only on the tubes' own nodes, five to nine of them.
- **Newton.** The factored Jacobian is reused across samples while it still converges. A long step is shortened as a whole, its direction kept.
- **When a sample fails.** Pseudo-transient continuation handles a sample that will not settle. A node that runs away (past 5 kV, or a NaN) sends the solver back to the operating point.
- **The operating point** comes from stepping the sources up from zero.
- **Tolerance.** The cell solves to 3 mV. Against 1 µV that takes a fifth of the Newton steps, and the ngspice match below holds.

Each tube model is written once, as a template over its number type, and serves three purposes:
- With dual numbers it gives the currents and their slopes.
- With an expression type it gives ngspice B-sources, so the deck that `Net::spice()` writes runs the same equations.
- Tabulated (2048 points, cubic Hermite, with hand-derived slopes) it is the fast path the cell runs. The test holds the fast path to the template within 1 % in current and 2 % in slope.

## The tubes

No published Koren models exist for any of these tubes, so each was fitted (fit.cpp, Nelder–Mead) to points read off its datasheet (frank.pocnet.net, r-type.org):

| Tube | Model | Fit |
|---|---|---|
| 6AU6 / 12AU6 | Koren pentode; the grid term made to vanish below cutoff (`below`), so a screen at 0 V draws nothing | within 5 %; gm 4064 / 4603 / 4858 µmho against 3900 / 4500 / 5200 |
| 6AK5 | the same | at the points |
| 6CY5 | the same | 19.1 / 9.8 / 3.8 / 1.14 mA against 18 / 10 / 4 / 1 |
| 13Z10, pentode section | the same | within 5 % |
| 6BQ7A | Koren triode, mu 38 | 9.13 mA, gm 6239 |
| 6BN6 / 4BN6, 13Z10 gated beam | the beam: va^1.5 gated by the limiter grid (a smoothed tanh), the plate's share of it, g3 tied to the accelerator as in every Metasonix use | within 1–3 % |
| 6AR8 | a Koren cathode current through the accelerator, split between the plates by tanh((d1 − d2)/20 V) | within 4 %, gm 3992; the off plate keeps 0.52 mA at ±15 V |

Every corner is made C1 (soft ramps), so Newton sees no kinks.

## Checked against ngspice

check.cpp builds each board and checks it against ngspice on the server:
- **DC.** It compares the node voltages with ngspice's `.op`.
- **Transient.** It runs a 0.25 s transient of a 220 Hz sine (`method=trap reltol=1e-4`) and compares the waveforms and their harmonics.

| Model | DC, worst node | Waveform difference, under the signal | Harmonics |
|---|---|---|---|
| TX-1 | 1.4 mV | 60.1 dB | −6.3 / −17.4 / −39.6 / −45.9 / −55.5 dB, as ngspice's |
| TX-2 | exact | 50.9 dB (main), 79.6 dB (the third tube's grid) | |
| TM-1, the pulse pair resting | 13 mV | 57.6 dB | |
| TM-1, the internal carrier | | 58.2 dB | |
| TM-7 | exact | 52.6 dB | |

Cost at 96 kHz (the oversampled rate of a 48 kHz core) on the brain's Raspberry Pi 4, with the machine at a load of 5:

| Model | Share of one core |
|---|---|
| TX-1 | 26 % |
| TX-2 | 20 % |
| TM-1 | 17 % |
| TM-7 | 31 % |

On the server's Xeon each model takes 12 to 21 %.

## Assumptions and departures

- **TX-1.**
  - R7, the gated beam's plate load, is 15k.
  - The gated beam's plate takes 0.6 of the beam.
  - The CV jack goes through R10 to the 13Z10 pentode's cathode.
- **TX-2.**
  - The vactrol (U1) is an LED through 100 Ω from the CV, with the cell's resistance at 2k·(mA/10)^−0.75, capped at 10 MΩ.
  - It attacks in 2.5 ms and releases in 35 ms.
  - Its resistance is updated every 16 samples.
- **TM-1.** Its drawing is labelled "PRELIMINARY SCHEMATIC, NOT YET VERIFIED". The model departs from it in three places:
  - **R17 is 47k, not the drawn 360k.** The drawing says R17 "may need to be varied". With 360k, both of the 6BQ7's grids sit in grid current and the pair never switches. With 47k it free-runs at 36 to 340 Hz over the lower three eighths of PULSE TUNE, and rests above that.
  - **The 6BQ7 pair is a tabulated source in the cell.** The pair is a cathode-coupled multivibrator. Solved as a circuit, each of its edges was a long Newton run, and with the carrier on the whole board cost about two Pi 4 cores. The cell instead drives the pair's grid with the waveform the full netlist gives there, tabulated against PULSE TUNE: frequency, low and high levels, duty, about 40 µs edges, and the resting voltage. What is lost is V3's plate pulling the pair's timing through C2 (2.2 nF). check.cpp still runs the full netlist, pair and all, which is the deck ngspice gets.
  - **The pair has its parasitics.** The 6BQ7's interelectrode capacitances (Cgk 2.85 pF, Cgp 1.15 pF) and 10 pF at each plate are in the full netlist. Without them ngspice cannot step through the pair's edges.
- **TM-1's carrier.**
  - It is the LM1458 relaxation oscillator, modelled as a Schmitt trigger: its threshold is out·10/110, it swings between ±10.5 V rails, it slews at 0.5 V/µs, and it charges C9 through R24 + VR4.
  - RANGE puts 5 µF in place of 220 nF.
  - The two deflectors get +0.901 and −0.901 of the carrier times CARRIER LEVEL.
  - The panel meter on the TX-2's plate shows the outputs' peak-to-peak volts (the `volts` meter); the TM-1's plate has a CRT drawn from the carrier, BEAM and LEVEL instead.
- **TM-7.**
  - C17 has a 100 MΩ bleed, so it is not left floating when SMASH is off.
  - The outputs are clipped at ±10.5 V, the op amps' rails.
- **Output levels.** Each model's output is scaled (`makeup` in main.cpp) so that at its defaults a −12 dB track comes out near −12 dB. TX-2's main output is quiet at its defaults, as the unit is.
