# Amnesia: the crosspoint board, and the rework it needs

Amnesia is a 16x16 analog crosspoint matrix (AD75019) driven by a Raspberry Pi Pico. It is likely
to become a Twonk limb: the core would route audio and CV through it. The design lives one folder
above this repository, in `amnesia/` (`hardware/` has the DipTrace project and its exports:
`kicad.net` and the Eagle 7 board `eagle_pcb.brd`). The boards are already made (v3), and they
do not work as built. This page lists what is wrong and how to fix it on the board.

It comes from a review of the netlist and the board file against the AD75019 datasheet (Rev. D),
done on 2026-12-09 while the project was still called groovecan.

## The board

- **U5, AD75019** (PLCC-44): 16 X inputs, 16 Y outputs, any X to any Y. ±12 V analog, 5 V logic,
  a 256-bit serial register (SIN, SCLK, PCLK, SOUT).
- **Buffered I/O**: each X input has an op-amp buffer with an AC/DC selector in front of it; each Y
  output has a buffer and a 50 k level pot after it.
- **Pico**: drives U5's register, reads MIDI through an H11L1 opto, and has CV and gate inputs
  (GATE1 through a transistor, Q1).
- **Power**: the Eurorack header (±12 V), or a DC jack feeding +5 V and a DC/DC module (J3)
  that makes ±12 V.

## What is wrong

1. **U5's two positive supplies are swapped.** The datasheet has pin 41 VDD = +12 V (analog) and
   pin 42 VCC = +5 V (logic, 4.5-5.5 V). The board has pin 41 on +5 V and pin 42 on +12 V. The
   logic supply gets 12 V and the rule "VDD never below VCC - 0.5 V" is broken; parasitic diodes
   between the two then pass current from +12 V into the +5 V rail. **This alone stops the board
   working.** Pins 4 (VSS, -12 V) and 43 (DGND, analog ground) are right.
2. **The two grounds are never joined.** `GND_ANALOG` (Eurorack ground, U5, all jacks, the
   decoupling) and `GND_DIGITAL` (DC jack, Pico, level shifter, MIDI) have no connection, yet the
   Pico drives U5's logic across the gap.
3. **J3's ground goes nowhere.** The DC/DC module's pins 2 and 4 are joined to each other and to
   nothing else (pin 5 is +5 V in; pins 1 and 3 go through L1/L2 to -12 V and +12 V). If those are
   the module's common, ±12 V only exists when the Eurorack header supplies it.
4. **Floating op-amp inputs.** In AC mode an X selector feeds its buffer through 10 µF with no
   resistor to ground, so the buffer drifts into a rail (DC mode with nothing plugged in does the
   same). A Y pin with no X routed to it is open, so its buffer floats too.
5. **The Pico is fed through VBUS**, through a diode from the board's +5 V. With USB plugged in
   that pushes 5 V back into the computer. The Pico datasheet wants VSYS, through a Schottky.
6. **GATE2 is miswired.** GATE2_IN pin 1 is unconnected, and in the KiCad export the GATE2 jack
   sits on the Pico's GP15 net: a Eurorack gate there can kill the Pico. GATE1 is right: jack,
   GATE1_IN, Q1's base, Q1's collector to the Pico.

## Rework, in order

**First:** if the board was ever powered with U5 fitted, the AD75019 has had 12 V on its logic
supply. Plan on a new chip.

The pictures come from the board file itself (see "The pictures" below). Yellow X: cut the trace
there. Green dashed line: add a wire. Magenta: add a Schottky diode (BAT54 or 1N5817; the bar is the
cathode).

![The whole board, the places to work on circled](amnesia/overview.png)

### A1. Pin 41 to +12 V, and the protection diodes (top side)

Landmarks, viewed from the top: pin 1 is the middle pad of the side facing the three decoupling
caps; going right the pads are 44, 43, **42**, **41**, 40, 1.27 mm apart. The caps are, from the
left, C -12 (`M_DEC_-12`), C +12 (`M_DEC_+12`, straight out from pin 1) and C +5 (`M_DEC_+5`,
straight out from pin 41).

1. **CUT 1:** the thin (0.25 mm) top trace, about 3 mm long, from pin 41 straight out to C +5's
   chip-side pad.
2. **WIRE 1:** pin 41's pad (or what is left of the stub) to C +12's chip-side pad, about 5 mm.
3. **D1:** anode on C +5's chip-side pad, cathode on C +12's chip-side pad. With the rework done
   that puts it from VCC (pin 42) to VDD (pin 41), as the datasheet asks.
4. **D2:** across C -12 itself, anode on its -12 V pad, cathode on its ground pad (VSS to DGND).

![U5 from the top: CUT 1, WIRE 1, D1, D2](amnesia/u5_top.png)

### A2. Pin 42 to +5 V (bottom side)

Pin 42's 0.5 mm top trace runs inward, under the chip, to a via about 3 mm inside the pad row
(about 5.5 mm right of pin 1's axis). On the bottom a trace leaves that via outward to the +12 V
net; nothing else is on this path. The picture is the underside, mirrored left to right as you see
it with the board turned over.

1. **CUT 2:** on the bottom, the trace leaving pin 42's via, right next to the via.
2. **WIRE 2:** also on the bottom, from pin 42's via to the +5 V via about 6.3 mm away, next to
   C +5.

![U5 from below: CUT 2, WIRE 2](amnesia/u5_bottom.png)

### B, C. The power entry

- **B. WIRE 3:** one wire, about 16 mm, from `POWER_C1`'s ground pad (the bulk cap at the power
  input, digital ground) to C4 pin 1 (analog ground). That is the single star point.
- **C. J3:** if the board runs from the DC jack, wire J3 pins 2 and 4 to ground, after checking the
  module's pinout. Or run from the Eurorack header only for now.

![The power entry: WIRE 3 and J3](amnesia/power.png)

### Afterwards (not needed for a first test)

- **Outputs:** 100 k-1 M from each Y buffer's + input to ground. Without rework: wire one X input
  to a grounded jack and have the firmware route every unused Y to it. (A later revision could
  put the 50 k level pot before each Y buffer instead: it biases the node and gives a
  low-impedance output.)
- **Inputs:** use the selectors in DC mode only.
- **Pico power:** move its 5 V feed from VBUS to VSYS, through a Schottky.
- **GATE2** (D on the overview): wire it like GATE1, jack to GATE2_IN to Q2's base.

## Before fitting or powering the chip

- With U5 out (socketed or not fitted yet), power the board from a **current-limited** supply and
  measure at the pads, against pin 43: **41 = +12 V, 42 = +5 V, 4 = -12 V**.
- Check continuity from the DC jack's ground to the Eurorack ground.
- Only then fit the AD75019.

## For the firmware

- The inputs are TTL (high at 2.4 V and up), so the Pico's 3.3 V drives SIN, SCLK and PCLK directly.
  SOUT's high is at least 2.8 V, so reading it back works too. No level shifter needed.
- The register is dynamic: keep **SCLK at 20 kHz or more** while shifting the 256 bits, then pulse
  **PCLK low** to latch.
- The first bit shifted in controls Y15/X15, the last Y0/X0.
- Switches pass the full ±12 V; on-resistance is about 150 Ω at ±12 V.

## For a new revision

Swap pins 41/42 in the symbol, add the two Schottkys, one star ground, a bias resistor on every
X and Y buffer input, the Pico on VSYS, GATE2 like GATE1, and J3's common to ground.

## The pictures

`limbs/amnesia/tools/rework.py` draws them from the Eagle board file (`brd.py` beside it reads the
file: parts, pads placed and rotated, and each signal's copper). It finds the pads, traces and vias
by net and position, not by fixed coordinates, so the marks follow the board:

```
python3 limbs/amnesia/tools/rework.py ../amnesia/hardware/eagle_pcb.brd /tmp/amn
for f in /tmp/amn/*.svg; do rsvg-convert "$f" -o "${f%.svg}.png"; done
```

The PNGs here were made that way, from the v3 board.
