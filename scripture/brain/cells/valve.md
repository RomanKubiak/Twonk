# valve: a synthesizer of vacuum tubes, on the POLY page

[![Listen: VALVE, Triode Acid, Glass Lead, Old Tubes](../../manual/sounds/poly-valve.avif)](../../manual/sounds/poly-valve.webm)

Twonk's own instrument (see [cells.md](../cells.md)): two tube oscillators and a sub, a ring modulator, noise, a mixer,
a tube filter and a tube VCA; three envelopes and two LFOs that are not tubes. Two notes at once. It is drawn as a circuit
that can be built, and every tube, op-amp, diode and transformer in it can be changed for another while it plays.

| Part | Where |
|---|---|
| The cell: values, texts, keys, resting | [main.cpp](../../../brain/src/POLY/VALVE/main.cpp), [Describe.hpp](../../../brain/src/POLY/VALVE/Describe.hpp) |
| The instrument: oscillators, envelopes, LFOs, the way of the sound | [Synth.hpp](../../../brain/src/POLY/VALVE/Synth.hpp) |
| The circuits: pair, filter, diode ring, op-amp, transformer | [Stages.hpp](../../../brain/src/POLY/VALVE/Stages.hpp) |
| The parts around a tube, worked out from it | [Design.hpp](../../../brain/src/POLY/VALVE/Design.hpp) |
| The sockets, and the thread that does the soldering | [Bench.hpp](../../../brain/src/POLY/VALVE/Bench.hpp) |
| A part's file, the folder of them | [Tube.hpp](../../../brain/src/POLY/VALVE/Tube.hpp), [Shelf.hpp](../../../brain/src/POLY/VALVE/Shelf.hpp), [tubes](../../../brain/src/POLY/VALVE/tubes) |
| The panel, on the neon kit | [panel.lua](../../../brain/src/POLY/VALVE/panel.lua), [neon.lua](../../../brain/src/CELLS/runtime/neon.lua) |
| Tests; the circuits against ngspice | [test_valve.cpp](../../../brain/test/test_valve.cpp), [check.cpp](../../../brain/tools/valve/check.cpp) |

The triode's, pentode's and gated beam tube's equations are those of the [METASONIX](metasonix.md) cell.

## Another tube, without compiling

Every part is a text file in `~/twonk/tubes` on the brain (beside the folder `cells`; `TWONK_TUBES` names another). The
cell writes its own 23 there when they are missing and looks at the folder every other second: a new file, or a changed
one, is on the panel's TUBES page within some seconds. What a file says is in
[README.txt](../../../brain/src/POLY/VALVE/tubes/README.txt), which is written there too. A SPICE line of Koren's triode
(`MU= EX= KG1= KP= KVB=`) can be pasted in as it is.

A session keeps a part's number. The cell's own have the first 23; a new file gets the next, kept in `numbers.txt`, up to
48 in all. A file that cannot be read is shown in red with what is wrong ("NO kg1"), and the socket keeps the part the
circuit was drawn for.

| Socket | Drawn for | Takes |
|---|---|---|
| OSC 1, OSC 2 | 2D21, a gas tetrode | gas tubes; triodes and pentodes, in a circuit of their own |
| PULSE SUB FOLD | 6N2P | triodes, pentodes |
| RING AMP | 6N2P | triodes, pentodes, op-amps |
| RING | 6N1P, two pairs | triodes, pentodes; four diodes in a ring; multiplier chips |
| RING IRON | a wire | transformers before and after the ring |
| FILTER, RESONANCE, VCA | 6N1P, 6N2P, 6AK5 | triodes, pentodes |
| MIXER, OUTPUT | TL072 | op-amps |

**MATCHED** works the parts around a tube out for that tube, by the rules of Design.hpp and to values one can buy, and
the panel shows them. **AS DRAWN** leaves the parts of the tube in the table and only puts the other one in, as with a
real board: it may be loud, thin or silent. The panel warns when a plate is over its volts or watts, and when a tube
whose heater is its cathode (the Nutube) would need a floating heater supply, as it does wherever its cathode is not on
the ground: in every pair and in every follower of the filter, eight there.

Transistors cannot be changed: here they only set currents.

## Presets

The first page, PRESETS, has 45 of them in nine kinds, each there to show something the synth does:

| Kind | What they show |
|---|---|
| BASS | the sub, a folded triangle, narrow pulses at 12 dB, oscillator 2 on the filter, a gliding acid line |
| LEAD | vibrato and glide, cross modulation, FM that dies away, the resonance as the only oscillator, everything driven |
| KEYS | short envelopes and the touch: an FM tine, a pluck, a clavinet, an organ, a mallet |
| PAD | slow LFOs on the filter and the folders, noise, squares, tubes at their oldest |
| MOTION | ENV 3 speeding an LFO up or running it down, started by the clock or by an LFO, sample and hold |
| WARP | the folders, FM, cross modulation, FM into a folder |
| STARVED | 38 V, a supply that sags, cold heaters, an LFO and an oscillator on the supply |
| RING | the ring modulator of tubes, of diodes, with steel transformers, of a chip, and swept |
| TUBES | Nutubes, ECC83s and an ECC82 in place of the usual ones, a duet, a drone that plays itself |

A tap sets one: every value it does not name goes to its default, except how the synth is played (channel,
the note and its trigger, TUNE, BEND), which stays. Below stand its name, what it shows, how to play it,
and up to three values it is there for, to be turned on the spot. Turned values are counted, and PUT BACK returns them;
INIT is the synth as it came. After a start the page finds the preset by the values: the nearest, if fewer than five differ.

**Your own.** SAVE AS keeps the sound as it is heard (so with MORPH part of the way, the mixture) under a name typed on
the page; MINE shows them instead of the factory's, and one of them has a DELETE, tapped twice. They are kept in
`insert-presets.conf` beside the preferences, under `effect valve`, only the values that are not their defaults, and
every VALVE on the POLY page has them.

**MORPH.** Two sounds: A is the one that is played, and turned on every page; B is a second set of all its values
(`b.cutoff`...), kept with the session. Tap A or B, and the next preset goes there; the values below the name
are then that side's. MORPH goes from A to B and back, and is one of the values the core's modulation reaches (it took
AGE's place among the first 64). Hertz and seconds go by their ratio, the others in a line; choices, octaves,
semitones and tubes change over half way, the tubes only if TUBES, HALF WAY says CHANGE. What the core moves a value
of A by, the mixture is moved by too. SWAP changes A and B over and turns MORPH round, so it sounds as before
and B can be turned on the other pages. The cyan mark on the slider is where MORPH stands with its modulation. While it is not at A,
the line under the name VALVE says both names and how far.

They are in [presets.lua](../../../brain/src/POLY/VALVE/presets.lua), one a line: `{ name, kind, what it shows, how to play it,
"id=value ..." }`, with a `!` before the values it is there to show, and go into the program in front of the panel's
Lua (`LUA_DATA`). They are matched in loudness (the level above 200 Hz, a low, middle or high key by kind), none
peaking much over full scale at velocity 100. `test_valve` plays each one, and fails at an id or a value the synth
does not have, or a preset too loud or too quiet. The presets of tubes use the parts AS DRAWN: MATCHED fits
the parts to the tube and so takes away most of what the tube changes.

## The power: starved, overfed, sagging

The page POWER turns the supply of the plates while it plays. The parts stay as they are for 150 V, so the tubes really
run out of volts, as on a bench with a variable supply.

| Value | What it does |
|---|---|
| SUPPLY | 20 to 250 V. Tubes made for less (a Nutube's 30 V) and the screens get their share of it, by a divider |
| CURRENT | 5 to 150 % of the pairs' tails: pulse, sub's sine, ring modulator, resonance, VCA. The filter's current is its cutoff |
| SAG | how far the supply gives way to the VCA and the filter: down in 15 ms, up again in 180 |
| HUM | 100 Hz on the supply, more of it under load |
| HEATERS | 2.5 to 6.3 V. The cathodes follow in seconds, a Nutube's filaments in a few tenths |
| TO SUPPLY | envelopes, LFOs, noise and oscillator 1 move it by up to 200 V either way, up to 2 kHz |
| WHOSE POWER | everything, the filter, the VCA, or the oscillators with the ring modulator |

SUPPLY, CURRENT, SAG, HUM and HEATERS can be modulated by Twonk too. What to expect:

- The VCA and the ring modulator change most. The 6AK5 gets louder and dirtier down to about 40 V, and goes under at 20.
- The filter hardly minds its volts: a cathode follower on a constant current does not. Cold heaters choke it: it no
  longer opens.
- The 2D21 does not mind either, and the pitch stays: a transistor sets it.
- Heaters over 4 V change little; below, peaks go flat first, then the tube dies.

A plate over its volts or watts is counted on the page and named on TUBES.

How: each pair, stage and follower is solved at eight supplies (20, 30, 44, 67, 100, 150, 194, 250 V, for one made for
150) and read between two of them. A cathode's most current follows Richardson's law from a temperature that follows the
heater's watts; `emission` in a tube's file says what it is when hot, else 30 times its `current`.

To build it: a high-voltage MOSFET as a source follower after the rectifier, its gate moved by the control voltage. Give
the first capacitor time to charge, and keep the heaters on a supply of their own. A tube run cold for long at full
volts loses its cathode; low volts and low heat together do it little harm.

## The circuit

150 V for the plates, +-15 V for the rest, 6.3 V for the heaters. Values as the panel shows them for the tubes it was
drawn for. As it starts it has 25 bulbs and 64 W of heaters (6.3 V, 10 A); ten of
the bulbs are the two wavefolders.

**Oscillator.** A capacitor that a transistor empties with a current that doubles by the octave (the usual pair of
transistors with a temperature resistor), and that the tube fills in one stroke.

```
 +100 V --[330R]-- A                    the thyratron strikes when its cathode has sunk far enough
                  (2D21) g1 -- -bias    under its anode, fills C, and lets go
                   K ---+----- buffer --> ramp
                        |
                       === C 4.7 nF
                        |   \
                       GND   transistor's current, 2x an octave (exponential converter)
```

With a vacuum tube, which does not strike, a comparator starts the stroke; the tube fills the capacitor as a cathode
follower and hands the wave on from a plate with a resistor. A gas tube needs time to let go: over about 3.4 kHz the
2D21 stays there, and so does the cell.

**Pulse, and the sub's sine.** The ramp against WIDTH into a pair of tubes, driven far over: a square with a tube's
corners. The sub is the ramp of oscillator 1 turned over by flip-flops (CD4013, CD4066), one octave down or two: a
triangle. The sine is that triangle into a pair, just as hard as bends it best; 0.1 % of third harmonic with 6N2P.

**Triangle and wavefolder**, one of each an oscillator. An op-amp's rectifier makes the triangle of the ramp. The folder is
five pairs in a row: a divider sets their grids a step apart, their plates are crossed over by turns, so what the first
turns up the second turns down again. FOLD drives the wave over up to all five. It has the tubes of PULSE SUB FOLD, and
their supply: starved, it folds less and thinner.

**The oscillators on each other**, both ways at once if wanted. FM is linear, into the converter's current: up to about
70 % the note stays, then the current stops at a tenth and the pitch rises. CROSS is exponential, into the
volts an octave, up to three octaves either way: wild, and the note goes with it. Each oscillator is taken before its
folder. MOVED lets an LFO or an envelope open FOLD and FM.

**The pair**, the synth's workhorse: VCA, ring modulator, resonance, pulse, folder.

```
        +150 V          +150 V
          |               |
        [5.6k]          [5.6k]         6N1P: 2.5 mA each, 5.6 k
          |---- out ------|            (6N2P 0.7 mA, 22 k)
   in+ --(V1a)         (V1b)-- in-     the difference to an op-amp
           \             /
            +-----+-----+   <- trimmer: both alike
                  |
             transistor's current = the volume
                  |
                -15 V
```

Its plates' resistors are small, a tenth of the supply. With the usual large ones a triode's gain hardly minds its
current: the VCA would not close evenly, and the ring modulator's oscillators would come through.

**Ring modulator.** Two pairs with their plates crossed over. Oscillator 1, through RING AMP, goes to the grids of both;
oscillator 2 shares a constant current between their tails. With tubes the two oscillators are about 20 dB under their
sum, with diodes and chips 20 to 40 dB. With diodes it is four in a ring, 600 ohms before it, 2.2 k after; the
transformers are RING IRON: with WIRE there are none, STEEL is dark and fills up in the bass, NICKEL is clean. AD633 and
MC1496 are chips; CD4066 is switches.

**Filter.** Four stages, each two cathode followers with a transistor's current under either cathode and a capacitor
between the two. The less current, the more a cathode resists, the lower the cutoff.

```
          +150 V    +150 V
             |         |
   in+ ----(V2a)     (V2b)---- in-     6N1P: 10 nF, up to 2.5 mA each at 20 kHz
             |         |
    out+ ----+---||----+---- out-      to the grids of the next stage
             |    C    |
             I         I               two equal currents, 2x an octave (nearly)
```

The fourth stage goes back to the input through a pair of its own (RESONANCE), which bends before the filter does and so
keeps the song within bounds. 12 dB takes the second stage, 24 dB the fourth. There are no photoresistors in it, as in
many tube filters: they are too slow for an oscillator or a fast LFO to move the cutoff.

**The rest**: mixer, output, envelopes, LFOs and noise by op-amps.

**What has to be worked out before one builds it:** the supplies, the exponential converters, how each stage's bias gets
to the next grid (the cell has its coupling where the panel does not show it: capacitors before the filter and the
VCA), the thyratron's grid. Nobody has built it. 150 V kills: discharge the capacitors, and one hand in a pocket.

## Playing it

One key has both oscillators. Of two or more, the lowest has oscillator 1 and the sub, the highest oscillator 2; they
share the filter, the VCA and the envelopes, as on an Odyssey. So with RING up,
a second key changes what is multiplied. NOTES > DUO is this, as the Laika's; MONO is the last key alone. The LFOs go from
500 s to 5 kHz, can follow the keyboard and can be started by a key. Envelopes, LFOs and noise move pitch, filter,
volume and supply, the oscillators the filter (and oscillator 1 the supply). ENV 3 moves the speed of either LFO as
well, by up to eight octaves up or down. It is started by the keys, or by the first key and then again by every turn of
an LFO or by Twonk's clock (which follows MIDI clock when Twonk does), 1/32 to 4 bars; with OPEN up, without a key too. The first 64 values can be modulated by Twonk, FOLD
and FM among them; the touch, the wheel and the bend range no longer. AGE makes the pitches drift and the
strokes come unevenly.

Where it plays, its strip, its MIDI destination and how the session keeps it: as the [JD-990](jd990.md) on POLY, any
number of them.

## How good it is, and what is a guess

[check.cpp](../../../brain/tools/valve/check.cpp) puts the same circuits into ngspice with the same tubes. The pairs
differ by a signal 69 to 70 dB under theirs, a ring of 1N4148 by 63 dB, of 1N34A and BAT41 by 35. The filter with 6N1P by
44 to 53 dB at the rate it runs at; its song is 652 Hz where ngspice has 659. The worst case is 6AK5 or a Nutube at
80 Hz, 35 to 38 dB.

- The tubes' numbers: 6N1P, 6AK5, 6AU6 and 6BN6 from the VACMOD and METASONIX cells; 6N2P
  as well; ECC83, ECC82 and ECC88 are Koren's; the Nutube was fitted to its data sheet, within
  some 15 % up to 30 V and 200 uA, a guess over that.
- The op-amps, chips and diodes have typical values; the transformers, AGE and the jitter of a gas tube are estimates.
- The oscillators are described, not solved as a circuit: the stroke's time, the tube's bend and jitter are in, the
  striking itself is not.
- The tubes in a pair are 3 % unlike, and the trimmer takes most of it away.
- Read between two supplies, a pair of triodes differs from the same in ngspice by a signal 28 to 56 dB under its own, the
  worst near 20 V; a pentode so low by about 23.
- Koren's equations were fitted at usual volts. Under some 40 V they are a guess, and so is every number of a cold
  cathode: nobody publishes those.
- The supply does not come through by itself where one tube has a plate to itself (ring amp, triode oscillators): what
  stands there is taken off. The filter's grid current loads the stage before it a sample late.
- There is no microphony, and the synth starts warm.

## What it costs

On the brain about 15 % of a core with two notes as it starts, 34 % with everything up and both LFOs at audio rate; next to
nothing at rest. Another supply than 150 V, sag or hum: 23 to 24 %. Moved by oscillator 1 26 %, by noise 37 %;
folders, FM and CROSS on both oscillators 20 %; everything at once, all of the power too, 67 %. It is there in 1.7 s with the usual supply only; the others are soldered
in the background, about 3 s more. It runs at twice the sample rate. The filter's tubes are read from a curve a tube, moved along for the
plate's volts: solved in full it was 72 to 81 %.

Do not time it on the brain at realtime priority: a program that keeps a core to itself starves the cells' heartbeats,
and the core kills them ("no heartbeat for 2 s"). `nice`, and the thread's own CPU clock, measure the same.
