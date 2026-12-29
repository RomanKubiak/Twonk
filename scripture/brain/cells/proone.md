# proone: the PRO-ONE

[![Listen: PRO-ONE, a bass, then a lead with the oscillators in sync](../../manual/sounds/acid-proone.avif)](../../manual/sounds/acid-proone.webm)

The ACID page's Pro-One, a process of its own: the Sequential Circuits Pro-One's board as a circuit
simulation, after the Technical Manual (TM100A, 12/81) and its schematics SD112 and SD121, played by the
panel, the keys and the sequencers the page always had. It is one of the
[instrument cells](../cells.md#instruments-abi-10): started while the synth is there and on, its panel,
parameters, MIDI destination and mixer track the core's. It is not an insert type.

| Part | Where |
|---|---|
| The cell | [brain/src/ACID/PROONE/main.cpp](../../../brain/src/ACID/PROONE/main.cpp) |
| The panel's values, the keys, the arpeggiator and its latch, the 40-note sequencer, the step sequencer, the clock | [ProOne.hpp](../../../brain/src/ACID/PROONE/ProOne.hpp), [ProOne.cpp](../../../brain/src/ACID/PROONE/ProOne.cpp) |
| The board: `p1::Board` (the chips and what is round them), `p1::pot` | [ProOneBoard.hpp](../../../brain/src/ACID/PROONE/ProOneBoard.hpp), [ProOneCircuit.hpp](../../../brain/src/ACID/PROONE/ProOneCircuit.hpp) (its figures, shared with the [PRO-600](pro600.md)), [ProOneBoard.cpp](../../../brain/src/ACID/PROONE/ProOneBoard.cpp) |
| Sessions from before | [ProOneSession.hpp](../../../brain/src/ACID/PROONE/ProOneSession.hpp), `ProOne::convert` |
| Tests | [test_proone.cpp](../../../brain/test/test_proone.cpp), [test_proone_board.cpp](../../../brain/test/test_proone_board.cpp) (the board against the manual's figures), [test_synth_cell.cpp](../../../brain/test/test_synth_cell.cpp) |

- Up to four, added and removed on the ACID page: parameters `proone.1.*` to `proone.4.*`, each with a MIDI OUT
  destination (any channel) and a mixer track, PRO-ONE, PRO-ONE 2...
- Takes notes, the pitch wheel (a deadband, then a fifth each way), and the mod wheel as its WHEEL parameter.
- Its clock follows the transport each block carries, when its LFO/CLOCK is set to TEMPO. On the LFO, the
  arpeggiator's first key starts the clock afresh and sounds at once.
- The 40-note sequencer memory: recorded in the cell, kept in `proone.1.seq1`, `seq2` and
  `mem1` - `mem40`, and given back to a cell that starts again. Only a set from the core (a session
  loaded) replaces it.

## How the two halves meet

`ProOne` stands where the 8021 was: `p1::Board::process` asks its `p1::Keys` once a sample for the DAC's volts
(OSC B's apart, for the step sequencer's PITCH OSC B), the gate and the trigger, and gives it the LFO's square.
`p1::Micro`, the board's own 8021 as paragraphs 1-2 and 2-10 to 2-14 describe it, plays when there is no `Keys`:
the board's tests. What the instrument never had was added to the board:

- the tellun mods: OSC A's sawtooth mixed toward its triangle, pink and red noise, the LFO inverted or as a sample
  & hold, RESONANCE as a destination, the filter's envelope inverted;
- `Panel::centred`: the OFFSET trims set with FREQUENCY at 5, so it tunes both ways (on the real one, 0 is in tune);
- `Panel::rest`: with the amplifier shut the filter is left out and only the oscillators' phases run on, unless the
  filter sings.

The core's AUDIO IN is not wired: NOISE is the noise.

## Sessions from before December 2026

The voice was another one, with other laws on its knobs. A session without the line `proone board` has its Pro-Ones'
knobs moved when it is loaded, to where the board gives the same pitch, cutoff, resonance, envelope times, LFO rate,
pulse width, glide and modulation depth (`ProOne::convert`); saved again it has the line. The factory settings went the
same way. Routes of the MOD page that move a knob are not scaled: they reach as far as the board's knob does.

## What is simulated, and from what

| Circuit | Parts | What comes of it |
|---|---|---|
| Panel pots | every 100K pot into its summing resistor | The laws bend (`p1::pot`): the filter tracks the keys at KEYBOARD AMOUNT 8.1 (R1191, R1173), goes supersonic at CUTOFF 7 (R1188, R1171), a pulse is square at 6.2 (R165, R169) |
| The oscillators' CV summers | U102/U103 pin 15, 100K an octave | FREQUENCY 1.25 octaves; OSC B's knob a rheostat (R153) in NORMAL, a divider to -15 V (R141) in LO FREQ: nothing at 10, 5.4 octaves down at 0; MASTER TUNE +/-1.9 semitones; the wheel's deadband |
| DAC and glide | U112, U109 (OTA), C141, Q105/Q106 | 1/12 V a key; a constant-rate slew (9 s for three octaves at 10, 2.7 s at 5), AUTO for 30 ms after a new gate |
| Oscillators | CEM 3340 x 3 | Sawtooth 0..10 V, triangle 0..5 V, pulse; band-limited; SYNC (Q101) resets OSC A on OSC B's edge; OSC B's summer gains 3.2 instead of 2 with TRIANGLE in; a cent or so of slow drift each |
| Mixer | R1147, R1148, R1152 into the 3320's first cell | Unipolar: the DC goes into the filter too |
| Noise and AUDIO IN | Q103, U108 | A preamp of 214 with its roll-offs, clipping at the rails |
| Filter | CEM 3320, 4 x 150 pF, U110 | Each cell slews freely one way and is limited the other (its input diode, 63 uA); buffers swing 12 V p-p; the resonance cell limits (tanh), fed by R1162/R1163; 18 mV an octave at pin 12 |
| Final VCA | CA3280 with diodes, R1141, R1142, Q104 | Linear to +/-4.3 V at the buffer (which has a gain of 3.4), then flat: OSC A alone at MIXER 10 comes out 1.3 dB under what the knob asks for; VOLUME turns the envelope down, not the audio |
| Envelopes | CEM 3310, 24K, 0.039 uF | RC curves from 0.94 ms up; the attack aimed above its 5 V peak; 0.6 s at ATTACK 6; a trigger needed to start an attack |
| Modulation | U101, the six switches | The DIRECT buffer (x2 of a third) and the WHEEL one (x6.1 of a third, then the wheel); OSC B reaches OSC A's pitch, the pulse widths and the filter at the oversampled rate |
| Microcomputer | U113 | As paragraphs 1-2 and 2-10 to 2-14 describe it |

It runs at four times the rate (192 kHz at 48 kHz) and comes down through a 96-tap filter. On the Pi 4: 8.5 % of
a core while it plays, 1 % at rest, a 128-frame block in 0.3 ms of its 2.7.

## Not from the schematic

The manual gives no figure for these, or the part is a trim; they are constants at the top of
brain/src/ACID/PROONE/ProOneBoard.cpp:

- the absolute tuning (the OFFSET trims, taken as set per 5-2) and perfect SCALE and HI TRIM;
- the noise transistor's level, the wheels' travel;
- the 3310's attack asymptote (6.5 V), the resonance cell's gain curve (set so the filter sings
  from RESONANCE 5.5, as 1-7 says: "between 5 and 6");
- the 3320 cell's limiting and the 3280's diode range are read off their data sheets, not
  measured: how hard MIXER 10 drives the VCA wants checking against a real one by ear.

## Not there yet

- AUDIO IN, GATE/CLK IN, the audio gate (-AGATE) and the envelope follower; CV IN, FILTER CV IN, the CV and GATE
  outputs.
- The 8021's scan timing (keys are taken at once).
