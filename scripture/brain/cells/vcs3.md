# vcs3: the VCS3

[![Listen: VCS3, in circles, tin bells, a UFO](../../manual/sounds/acid-vcs3.avif)](../../manual/sounds/acid-vcs3.webm)

After EMS's VCS3 of 1969, "The Putney": three oscillators, noise, a diode ladder filter, a ring modulator, an envelope
shaper, a spring reverb and a stick, none of them joined to anything until a pin is put in the board.
[Vcs3.hpp](../../../brain/src/ACID/VCS3/Vcs3.hpp), [Vcs3.cpp](../../../brain/src/ACID/VCS3/Vcs3.cpp), its face
[Vcs3Panel.cpp](../../../brain/src/ACID/VCS3/Vcs3Panel.cpp), the process
[main.cpp](../../../brain/src/ACID/VCS3/main.cpp). It is one of the [instrument cells](../cells.md#instruments-abi-10): up to
four, `vcs3.1.*` to `vcs3.4.*`, each with a mixer track (VCS3, VCS3 2...) and a MIDI OUT destination.

![The VCS3](../../manual/images/acid-vcs3.png)

## Where it comes from

| Part | After |
|---|---|
| The oscillators' waves and what SHAPE does to them | `seam.vcs3.lib` of the [SEAM's Faust libraries](https://github.com/s-e-a-m/faust-libraries) (Giuseppe Silvi). The library holds the oscillators only |
| The filter | M. Civolani and F. Fontana's equations of the diode ladder (DAFx 2008), checked against [Tim Stinchcombe's analysis](https://www.timstinchcombe.co.uk/index.php?pge=diode) |
| The board, the knobs and their places | photographs of the instrument and its [brochure of 1969](https://www.theatrecrafts.com/archive/documents/ems_vcs3_brochure1969.pdf) |
| 0.32 V an octave, the knobs' ranges | the same, and [these notes](https://notebook.zoeblade.com/VCS3.html) |

The code is C++ of our own, not Faust's, so that every pin can be summed at every sample; the panel has no Faust logo for that
reason. **Our own estimates**, with no measurement behind them: the spring, what the yellow and the green pin let
through, how hard the filter is driven, and the levels. It has not been compared with a real one by ear.

## The board

`pins1a`, `pins1i` to `pins16a`, `pins16i`: two values for each row, its holes A to H and I to P, two bits a hole: 0 empty, 1 white (all of it), 2 yellow (35 %),
3 green (8 %). `Vcs3::pinControl`, `pinOf` and `withPin` do the sums.

Every sample, each column adds up the rows that have a pin in it, in volts, whether they are sound or control. Any output
can go to any input, its own included. What goes round a loop is one sample late, at twice the output's rate, and there is a
soft limit in every loop, so a loop sings and does not blow up.

| Rows | | Columns | |
|---|---|---|---|
| 1, 2 | oscillator 1: sine, ramp | A | the meter |
| 3, 4 | oscillator 2: square, triangle | B, C | the two outputs |
| 5, 6 | oscillator 3: square, triangle | D | the envelope shaper |
| 7 | noise | E, F | the ring modulator |
| 8 | input 1: **the keys** | G | the reverb |
| 9 | input 2: **how hard they are struck** | H | the filter |
| 10 | the filter | I, J, K | the oscillators' frequencies |
| 11 | the trapezoid, a voltage | L | DECAY |
| 12 | the shaper's signal | M | the reverb's mix |
| 13, 14 | ring modulator, reverb | N | the filter's frequency |
| 15, 16 | the stick, across and up | O, P | the outputs' levels |

## What differs from the instrument

- **Inputs 1 and 2 are the keyboard**, not sockets. Nothing is played from outside through it yet. At 5 the knob of input 1 is in
  tune, and the keys need their pin in row 8 (I, J for oscillators 1 and 2) to be heard as notes: 0 V is middle C.
- **OFF** at its end is MANUAL: the shaper waits for a key or the red button. Before that it starts itself again and again.
- **TRAPEZOID** has nothing in its middle and turns the voltage over below it.
- GLIDE, OCTAVE, TRIGGER, DRIFT, WHEEL TO and VOLUME are not on the original.
- The stick stays where it is left. The mod wheel is its up and down; WHEEL TO: STICK makes the pitch wheel its left and right.

## Resting

With pins straight to an output it drones with no key, as it should. It rests when it has been silent for 45 seconds with no key
held, and only with OFF at MANUAL, since a shaper that repeats may be slow. A rested one wakes with the next key, the red
button or any knob or pin that changes.

## The panel

The cabinet folded flat: the upright panel at the left, the desk at the right. Numbers and letters are the board's: a number is
the row a knob feeds and lights with it, a letter the column that reaches it. Along the board a row glows as loud as it
is (`Vcs3::Light`, in the cell's states from `cell::stMemory`), and goes on up the column from each pin.

The neon step sequencer below is [NeonSteps.hpp](../../../brain/src/ACID/NeonSteps.hpp), which the
[ACID LAMA](lama.md) has too.

## Cost

3.3 to 5.6 % of one of the Pi 4's cores, by the preset (128 frames at 48 kHz, the synth by itself), with no block over 7 % of its time.

## Tests

`make test_vcs3` in `brain/test`: the waves, their tuning and what is folded back, the filter's slope and where it whistles, the shaper's times,
every pin, loops, the spring, the presets' levels, every control's ends. `make run-test_synth_cell`: the cell against the same
class, sample for sample. `TWONK_ACID_VCS3=1 TWONK_VCS3_DEMO=4 ./build.sh screenshot --view ACID --set vcs3.1.here=1` draws it with its
lights on and no sound running, the number being the preset (0 to 21); `TWONK_VCS3_SEQ=1` shows the sequencer.
