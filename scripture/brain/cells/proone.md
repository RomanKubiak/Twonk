# proone: the PRO-ONE insert

The PRO-ONE insert type runs through this cell (see [cells.md](../cells.md)): the Sequential
Circuits Pro-One's board as a circuit simulation, after the Technical Manual (TM100A, 12/81) and
its schematics SD112 and SD121. It is an instrument in an insert slot: MIDI plays it, and what the
slot carries is its AUDIO IN jack.

The core has a Pro-One of its own on the ACID page ([brain/src/ProOne.cpp](../../../brain/src/ProOne.cpp)),
written from the operation manual: what the panel does, with the tellun mods and a step
sequencer. This one is written from the service manual: what the board does. The two are
separate; nothing of the core's was changed.

| Part | Where |
|---|---|
| The cell: values, MIDI, AUDIO IN, meters | [brain/cells/proone/main.cpp](../../../brain/cells/proone/main.cpp) |
| The board: `p1::Board` (the chips and what is round them), `p1::Micro` (the 8021), `p1::pot` | [brain/cells/proone/ProOneBoard.hpp](../../../brain/cells/proone/ProOneBoard.hpp), [ProOneBoard.cpp](../../../brain/cells/proone/ProOneBoard.cpp) |
| Its panel: two pages, VOICE and MODULATION | [brain/cells/proone/panel.json](../../../brain/cells/proone/panel.json) |
| Tests | [test_proone_board.cpp](../../../brain/test/test_proone_board.cpp) (the board against the manual's figures, and its cost), [test_proone_cell.cpp](../../../brain/test/test_proone_cell.cpp) (the cell: scan, panel ids, MIDI, AUDIO IN); `make test_proone_board test_proone_cell` in brain/test |

It describes itself as `synth`, a stereo pair in and out, and takes notes, controllers and pitch
bend (`proone --describe`). Its values are the slot's, `<slot>.p1.<id>` ("track.2.fx1.p1.cutoff").

## Playing it

- It takes what the MIDI hub sends the **VACMOD** destination, as every cell that takes notes
  does (cells.md, "MIDI"), on MIDI CH (ANY, or 1..16).
- MIDI 69 is A-440 with OSC A's OCTAVE at 1 and FREQUENCY at 0, as paragraph 5-2 tunes it. The
  keyboard is the DAC's six bits: MIDI 23..86; notes outside come in by octaves.
- The pitch bend is the PITCH wheel: nothing for the first bit of travel (D101/D102), a fifth at
  the ends. CC 1 is the MOD wheel, on top of the MOD WHEEL value. CC 120 and 123 let every key go.
- KEYS NORMAL: the lowest key held, one trigger for a run of held keys. RETRIG: the newest key,
  a trigger each. GATE REPEAT: the LFO gates the last key. DRONE: the gate held on. ARPEGGIATE UP
  or UP/DOWN: the held keys a step a clock, the LFO restarted by the first key.
- Knobs are 0..1 and read as the panel's dial, 0.0 to 10.0.
- EXT INPUT ON is a plug in AUDIO IN: the slot's pair summed to mono, 1.0 as one volt, into the
  board's preamp in place of the noise. The preamp has a gain of 214: a line-level track clips in
  it unless NOISE/EXT is low. With EXT INPUT OFF the slot's signal is not heard at all.
- The output is mono on both channels, the VCA flat out 3 dB under full scale.

A block the cell does not finish in time goes out as the slot's dry input (cells.md): for this
cell that is the track under it, not silence.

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

It runs at four times the rate (192 kHz at 48 kHz) and comes down through a 96-tap filter. On
the build host (x86) it takes 3.5% of a core; it has not yet been timed on the Pi 4.

## Not from the schematic

The manual gives no figure for these, or the part is a trim; they are constants at the top of
ProOneBoard.cpp:

- the absolute tuning (the OFFSET trims, taken as set per 5-2) and perfect SCALE and HI TRIM;
- the noise transistor's level, the wheels' travel;
- the 3310's attack asymptote (6.5 V), the resonance cell's gain curve (set so the filter sings
  from RESONANCE 5.5, as 1-7 says: "between 5 and 6");
- the 3320 cell's limiting and the 3280's diode range are read off their data sheets, not
  measured: how hard MIXER 10 drives the VCA wants checking against a real one by ear.

## Not there yet

- The sequencer (SEQ 1, SEQ 2, RECORD) and the arpeggiator's latch.
- GATE/CLK IN, the audio gate (-AGATE) and the envelope follower; CV IN, FILTER CV IN, the CV and
  GATE outputs.
- The 8021's scan timing (keys are taken at once).
- A front panel drawn as the instrument's (the panel is the core's boxes, two pages).
