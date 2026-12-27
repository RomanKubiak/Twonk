# evolver/ — a Dave Smith Evolver, to stand beside the real one

A simulation of the DSI Evolver for a **Teensy 4.1 + audio shield Rev D**,
written so it can take a place in a poly chain behind the hardware Evolver on
the bench. One Evolver is one voice; a chain of them is the polyphony. This
board pretends to be several of the units you would otherwise have to buy.

That goal decides most of the design. It is not enough to sound *like* an
Evolver in isolation: it has to sound like **the one next to it**, playing the
same program, which means programs have to cross over intact and the note
distribution has to match. So the parameter numbering, the SysEx format and the
chain semantics are the hardware's, taken from the operation manual, not
invented here.

## State

The whole instrument plays: every program parameter and sequencer step is
decoded, the 512 factory programs are built in, and most curves are fitted to
the unit on the bench (`../../limbs/evolver/tools/compare`, the *measured* rows below). As checked
on 2026-12-27; see *What is not done* for the rest.

### Where the work stands (2026-12-27)

On the bench's Teensy 4.0 (USB serial 21269740, on the brain) runs commit `cb59fcd6`. The real Evolver stands beside it, wired as
under *Comparing it with the real one*; all 512 stored programs of the two were read out and are the same.

| what | state |
|---|---|
| Triggering | done: 85 cases against the unit; what differs is Ext Env / Ext Seq / Ext Once and Key Step with overlapping keys. After the sound work `modes0` and `details` were run again, 0 of 26 differ; the other five parts were not |
| Sound | done for now: 88 factory programs recorded on both, median spectrum difference 3.5 dB (5.2 before; the unit against itself 1.8), envelope 3.3 (2.2), level spread 4.4 dB (7.3) |
| Host tests | all seven pass (`test/`: sequencer, features, voice, mod, sysex, polychain, destinations) |
| External input | **next**; nothing measured yet |

To go on:

1. Wire the Tascam's headphones to the Teensy's audio input too (they already feed the Evolver's).
2. Send pulses from the Tascam's playback and measure Trigger Select 6 - 9 and 12 on the unit: the threshold, which side counts,
   how the steps move, and the one trigger Ext Once gives at a start. Then write them into `Sequencer.cpp` / `Engine.cpp`, where
   they are their MIDI and Seq counterparts for now.
3. Compare the programs with Ext In Volume up (4/54 is one), which cannot be judged without an input.
4. If the sound is taken up again, the farthest programs without an input are 4/12, 4/102, 3/6, 3/66, 4/34 and 3/108
   (`evo_sound.py model` on a recorded run says within a minute whether a change helps, without flashing).

Flash with `EVOLVER_SERIAL=21269740 ./build.sh upload-on atom@<brain> teensy40`; another Teensy hangs on the same computer, and the
loader's first try often fails and its second works.

| part | state |
|---|---|
| SysEx packed MS-bit format | done, checked against the manual's byte counts |
| Program parameters 0 - 127, sequencer steps 0 - 63 | all decoded (`Program.cpp`, `Engine.cpp`) |
| Factory programs | the 4 x 128 set built in (`FactoryPrograms.cpp`) |
| Program memory | 4 x 128 on the board's flash over the factory set; Program Data stored, Request Program answered |
| Analog oscillators 1 and 2 | band-limited saw/triangle/pulse, hard sync 2 -> 1; level law and pulse widths measured |
| Digital oscillators 3 and 4 | the 128 waveshapes dumped from the unit; exponential FM and ring mod measured, to 0.1 dB up to FM 30 |
| Lowpass, 12 and 24 dB, per channel | an OTA cascade (not a Curtis model); cutoff, key tracking, envelope amount measured |
| Highpass | four-pole, placeable on the output or the input; corners fitted to the unit |
| Envelopes | delay-ADSR, linear or exponential; stage times measured (100 - 110 extrapolated) |
| LFOs | rate curve, amount curve, key sync, tempo sync measured |
| Modulation matrix | 25 sources, the whole destination table 0 - 68, 4 slots plus the built-ins |
| Tuned feedback loop, with grunge | tuning, band and return level measured |
| Delay, three taps | times measured to the sample, their modulation too; both feedback paths |
| Distortion, before or after | drive curve measured (above 20 extrapolated) |
| Output and input hack | bit truncation, 16-bit word down to 2 bits at 14 (inferred) |
| Stereo external input | routing, level, hack, peak and follower |
| Sequencer | 4 x 16, every trigger mode, Key Mode, shape sequencing; Tempo and the MIDI-out rows |
| Glide | measured, fingered and key-off variants |
| Main parameters | 2 Master Volume, 3 Master Transpose, 7 MIDI Clock |
| Sample rate / audio path | 48 kHz, float throughout, 32-bit I2S to the codec |

## The instrument being simulated

Four oscillators, and the stereo split starts at them rather than at the end:

- **Oscillator 1** is analog, hardwired to the **left** channel; **2** is analog,
  hardwired to the **right**. Sawtooth, triangle, a saw/triangle mix, or pulse,
  and oscillator 2 can hard-sync oscillator 1.
- **Oscillator 3** is digital, hardwired **left**; **4** is digital, hardwired
  **right**. Each reads one of 128 Prophet VS waveshapes.

The cross-modulations run within each pair, not between them. Oscillator 2 hard
**syncs** oscillator 1, which is the analog pair; the digital pair has **FM** and
**ring modulation** in both directions at once, 4 into 3 and 3 into 4. Sync is
why oscillator 2 is rendered first in the sample loop: it has to wrap before
oscillator 1 produces the sample, not after it.

**Slop** (0 - 5) lets each oscillator wander. The manual is blunt that the real
ones are "very accurate, and will not drift", so this is deliberate untidiness
rather than a flaw being reproduced; it is a slow random walk pulled back
towards true, a few cents at the top setting, and the manual itself says to
reach for a random LFO if you want more.

The filters are a **24 dB lowpass that can be tapped at 12** - twelve cannot
self-oscillate, because two sections never reach the half turn of phase the
loop needs - and a **two-pole non-resonant highpass** which, like the
distortion, can sit either ahead of the lowpass (where it reaches only the
external input, the digital oscillators and the noise) or after the amplifier.

So the left channel is oscillators 1 and 3, the right is 2 and 4, and the two
sides never meet inside a voice. That is the instrument: an Evolver summed to
mono is not one.

The analog section is not the end of the signal path. After the filters and
the analog amplifiers the signal is **digitised again** - 24-bit converters at
48 kHz - and goes back into the DSP, which is where the delay lives. That is
why the engine runs at 48 kHz: a unit meant to chain with an Evolver should
not be running at a different rate from one. It is also why the tuned feedback
loop is more than a filter sweep, since it crosses the converters once per
trip around.

The chain follows the signal path's own block diagram:

```
osc 1 + osc 3 ──┐                                    ┌─ 4 multi-tap delay lines ─┐
   + noise      ├─(+)─ effects ─ DAC ─ lowpass ─ highpass ─┬──────────────────────┤
   + ext in     │  ▲                  (analog)   (analog)  │                      │
                │  └──── feedback gain ◄── ADC ◄───────────┘                      │
                │       "Dave's fave": a tuned loop around the filters            ▼
                └────────────────────────────────── VCA ──────────────────────── (+)
                                                                                  │
                                                        analog diode distortion ◄─┘
                                                                  │
                                                             sound out
```

Two things in there are easy to get wrong and are worth saying plainly. The
**feedback loop encircles the analog filters** - out through the converters,
through both filters, back through a gain into the summing node - which is why
its frequency control is a loop length and not a filter, and why the manual
warns that the filter cutoff and pole count pull its pitch sharp or flat. And
the **delay returns after the amplifiers**, not before, so it is not something
the envelope can close down.

## The delay

Three taps, which is what the manual documents and what its modulation
destination table lists as `Dt1` to `Dt3` with a `DtA` alongside.

The line is mono - the manual is explicit that the left and right channels are
mixed into a single delay - however many taps read it. Two feedback paths leave
the summed taps: one back to the line's own input, and one back to the *filter*
input, which is the extreme one.

## Poly chain

On the hardware this is global parameter 9, and it has three settings, which
`ChainMode` mirrors:

| value | meaning |
|---|---|
| 0 | normal MIDI; the out jack is simply a second out |
| 1 | all MIDI control data is echoed to the out jack |
| 2 | only note data is echoed |

A chain is built by running the controller into the first unit, that unit's MIDI
out into the next, and so on, with every unit on the same channel. Each unit
plays what it can and passes the rest down the wire.

**What is assumed here, and needs checking.** `PolyChain::assign` implements the
division of a chord as "the units ahead take the first notes, this board takes
the rest", counting notes as they arrive. That is a guess at what a real chain
does, not a measurement. The tests pin down only that the guess is
self-consistent - no note played twice, none dropped, releases freeing what they
should - so that when it is checked against your Evolver, only the rule has to
change. Checking it is the first thing to do with real hardware attached.

## Programs crossing over

A program is 128 parameter bytes followed by 64 sequencer bytes, sent in the
"packed MS bit" format: seven data bytes lose their top bits, which travel
ahead of them in an eighth byte. The manual states two byte counts without
explaining them - 192 bytes become 220, and 256 waveshape bytes become 293 -
and those are exactly what a short final packet produces, so `test_sysex`
checks both. They are the reason to believe the encoder is right.

`evolver/program-parameters.txt` is the parameter list as the manual prints it.

**The waveshapes came from the Evolver on the bench**: a waveshape request
(SysEx `0x0B`) per shape, all 128 kept in `RomWaveshapes.cpp`
(`../../limbs/evolver/tools/dump_evolver.sh`). The harmonic series in `WaveBank::initPlaceholders`
only stands where a shape is missing, and none is.

**The board keeps programs as the unit does.** A Program Data dump (`0x02`, with
a bank and a number) is stored in that slot of the board's memory - four banks
of 128 on a LittleFS in the Teensy's own flash, shared by both instances, kept
over power cycles and reflashes - and a slot nothing was stored into plays its
factory program. Program Change loads from there, a Request Program Dump
(`0x05`) is answered with Program Data, and an Edit Buffer dump (`0x03`) only
replaces what plays. Storing writes the flash, which stalls the processor for
a few milliseconds: the audio can click as a program is stored.

## PPG mode, which is not the same thing

`DigitalMode` lets oscillators 1 and 2 be PPG-style wavetable oscillators
instead of VS ones. These are genuinely different instruments rather than two
settings of one, which is why both are here:

- the **Evolver** picks one of 128 fixed waveshapes and modulates around it;
- a **PPG** sweeps a position through a table of 64 waves, so the timbre moves
  continuously as the position is swept. The sweep is the instrument, not a
  modulation of it.

`ppgSweep` blends between adjacent waves, as the later machines did;
`ppgStepped` jumps between them, which is coarser and part of the earlier
machines' sound. Waves are stored at 8 bits because that is the width the
hardware used.

## Can the Curtis filter be simulated from ngspice?

Usefully, yes - but not by simulating the part, and the simulation is not where
the best answer comes from.

**What stands in the way.** The part is a **PA397**, a stereo dual filter Doug
Curtis made at OnChip Systems on the **CEM3396 / CEM3389** topology, so one
package carries both channels of a voice. That lineage settles something that
was otherwise guesswork: the CEM3396 is itself a switchable two or four pole
lowpass, so the Evolver's twelve and twenty-four decibel settings are the
chip's own and not something built around it.

What it does not give you is a model. There is no official SPICE model for any
CEM part, the dies were never published, and the PA397 is a reissue made for
one customer. So there is nothing to download and nothing to decap - but there
are CEM3396 and CEM3389 datasheets, and they carry block diagrams and the
control-law numbers, which is a much better starting point than nothing.

**What can be done instead.** The topology is not a secret: a Curtis-style
voltage-controlled lowpass is four transconductance cells, each charging a
capacitor, with the fourth fed back to the input. The cell is a bipolar
differential pair, so its transfer is `Iabc * tanh(Vd / 2Vt)` - and that one
nonlinearity is most of the character. That much is worth building, and it
answers questions the datasheet never would. Biased for a 1 kHz corner it gives:

| feedback | peak | peak at | gain at 50 Hz |
|---|---|---|---|
| 0 | -0.0 dB | - | -0.0 dB |
| 2 | -1.8 dB | 795 Hz | -9.5 dB |
| 3.5 | +7.8 dB | 945 Hz | -13.0 dB |
| 3.9 | +19.3 dB | 1001 Hz | -13.8 dB |

The bass falling nearly 14 dB as the resonance comes up is the ladder's
signature, and it is the thing a naive resonant filter does not do.

Push the feedback past four and it sings on its own, at 850 Hz and **23.9 mV**
peak. That number is the useful one: it is about 0.46 of the differential
pair's own `2Vt` = 51.7 mV, which is to say the self-oscillation amplitude is
pinned by the transistor physics and not by the supply rails. It is why a
ladder settles into a steady, modest sine instead of growing until it clips -
and reproducing *that* is worth more than matching a frequency response.

**What SPICE will not give you**: the trimming of the exponential control law,
the die's parasitics and offsets, the noise floor, or the resonance behaviour
of whichever part is actually in the box.

**The better source is on your bench.** You own the instrument. Sweeping the
real filter - a tone through it at a grid of cutoff and resonance settings,
recorded back through the interface - measures the thing itself rather than a
plausible relative of it, and the same rig that measured the other synth in
this repository already exists. The honest plan is both: SPICE for the shape of
the nonlinearity, measurement for the numbers, and an A/B against the hardware
to say whether it worked.

`Filter` is currently a plausible OTA cascade and says so in its own header. It
is the obvious next thing to replace once there are measurements to replace it
with.

## The board: two mono Evolvers

The firmware runs **two separate mono Evolvers**, each on its own MIDI channel,
its own audio board and its own PSRAM chip:

| instance | MIDI channel | audio board | I2S data out / in | delay memory |
|---|---|---|---|---|
| A | 1 | first Rev D (codec at 0x0A) | pin 7 / pin 8 | PSRAM chip 1 (0x70000000) |
| B | 2 | second Rev D (codec at 0x2A, address pad bridged) | pin 32 / pin 6 | PSRAM chip 2 (0x70800000) |

Each takes its board's **line in** as its external input and plays out of the
same board's **line out**, so the four inputs and four outputs are two stereo
pairs, one per Evolver. The boards share MCLK (23), BCLK (21), LRCLK (20) and
I2C (18, 19). Notes, all-notes-off (CC 120, 123) and CC 119 (reset the peak
load reading) arrive over USB MIDI and the DIN port alike; the channels are
`-D EVOLVER_CHANNEL_A=` / `-D EVOLVER_CHANNEL_B=`.

**Program parameters arrive as SysEx**, as a real Evolver takes them (it has
no NRPN): the Program Parameter message `F0 01 20 01 01 nn ls ms F7`, the
Sequence Parameter message, edit-buffer dumps, and the edit-buffer request,
which each instance answers with a dump of its own program. The message has
no channel, so the board shows up as **two USB MIDI ports** and the port says
which Evolver: **Evolver 1** is A, **Evolver 2** is B (the ALSA client is
"Evolver"); SysEx on the DIN port goes to A. A USB serial port carries the
debug output. Teensyduino's `USB_MIDI4_SERIAL` has four ports and no names, so
`../../limbs/evolver/tools/usb_evolver.py` patches its descriptors as they are built: two cables,
jack names "1" and "2" (Linux names a port "<product> <jack>"), and the product
name from `../../limbs/evolver/src/teensy/usb_name.c`, which also sets the manufacturer to "twonk"
(as on every Twonk board). `/dev/serial/by-id/*_Evolver_*` (`usb-twonk_Evolver_<serial>`) finds
the board for uploads (never
`*Teensy*`: the mixer's Teensy is on the same host, and its loader took this image
once; `EVOLVER_SERIAL=` picks one board by serial number).

**Over USB each port is one instance on any channel** - notes, controllers and
Program Change as well as SysEx - so the two never cross; the DIN port carries
both, told apart by channel. **The poly link** joins them: with it on, a note on
A's port that A is busy with goes to B, and B follows A's program, wheels and
pitch bend - one two-voice instrument, or three with a hardware Evolver in
front passing on what it cannot play. It is off at start-up; CC 102 on A's port
turns it on (any value but 0) or off (0), which the CTRLR panel's POLY CHAIN
switch sends. **The sequencers' MIDI rows** (MIDI Note, Velocity, Mod Wheel,
Pressure, Breath, Foot) send out of the instance's own port and the DIN out on
its channel. **Main parameters** (SysEx `0x09`) 2, 3 and 7 are held: Master
Volume, Master Transpose (36 as played) and MIDI Clock (2 or 3 take MIDI clock,
0 or 1 ignore it; taken until told otherwise). `../../limbs/evolver/include/ProgramSpec.hpp` is the parameter table (names,
ranges and defaults from the v3.2a manual) that both this firmware and the
core's EVO panel use, and `../../limbs/evolver/src/Program.cpp` decodes a value into the voice.

Each instance gets a 2 s delay line (375 KB) at the start of its chip; with
only one chip found the two share it, half each. With none (a Teensy 4.0) each
gets a 1.25 s line in internal RAM, stored as **16-bit** as the unit's own delay
memory is: the line's +-2 span on the full 16 bits, written truncated toward zero
so a feedback loop cannot hold a step for ever and the voice still goes idle.
That costs about 66 dB of separation from the float line, measured in
`test_features`. The status line on the USB serial port says which. A missing codec does not stop its instance: it still renders, nobody
hears it. With the test arpeggio (`-D EVOLVER_TEST_SEQUENCE`) both play, B a
fifth above A; the two together take about 23% of the processor.

Two things the bring-up taught, both now guarded in the code:

- **The audio interrupt starts before `setup()`** - the I2S objects start it as
  the globals are built - so `AudioAdapter` renders nothing until `start()`.
- **DMAMEM is not cleared at start-up.** The engines live in the tightly
  coupled RAM (cleared, and faster); the buffers that stay in OCRAM are cleared
  by `setup()` before they are handed out. A phase wrap that loops (`while
  (phase >= 1) phase -= 1`) hangs the board the first time garbage makes a
  phase infinite, so phases wrap with `wrapUnit()`, which always returns.

## Memory

As built (two instances, 2026-11-19):

```
RAM1: 68,024 code, 217,472 variables       208 KB free for locals
RAM2: 106,400 variables                    417 KB free
```

Nothing allocates: each voice is handed its memory and the banks are fixed
arrays, so the audio interrupt never waits on a heap. Beyond the delay, PSRAM
would still buy **more PPG tables** (`ppgTableCount` is 8, where a PPG carried
about thirty) and **full-rate waveshapes** rather than 128-sample tables.

## Building

```sh
limbs/evolver/build.sh                                  # host tests - no board needed
limbs/evolver/build.sh firmware [teensy41|teensy40]     # firmware through PlatformIO (4.1 by default)
limbs/evolver/build.sh upload [teensy41|teensy40]       # build and flash a Teensy attached here
limbs/evolver/build.sh upload-on atom@twonk teensy40   # build here, flash the Teensy on the core
```

A **Teensy 4.0** runs the same firmware: same chip and RAM, so it fits with the same
room (on 2026-11-15: 160 KB of its 1.94 MB flash, 342 KB of RAM1 and 336 KB of RAM2
free), but it has no PSRAM pads, so the delays are the 16-bit internal lines
(1.25 s each, above the hardware's second); as built on 2026-12-03 that leaves
237 KB of RAM2 free. `upload-on` copies the
`.hex` to the host and flashes with `teensy_loader_cli` there, asking a board already
running this firmware to reboot into its loader, so the program button is only needed
when it is not.

The DSP has no Arduino in it on purpose, so all of it builds and runs on the
host; only `../../limbs/evolver/src/teensy/` needs the board. That part uses Chip Audette's
[OpenAudio_ArduinoLibrary](https://github.com/chipaudette/OpenAudio_ArduinoLibrary)
rather than the stock audio library, for two reasons: its blocks are float, and
its I2S path carries 32-bit words scaled from float by 2^31 where the stock
one carries 16. The Evolver's own converters are 24-bit, so a 16-bit link was
the one place this build threw away more than the hardware does. It also takes
the sample rate at runtime through `AudioSettings_F32`, which is how 48 kHz
reaches it; the codec driver is still the stock library's and reads the
compile-time define, so both are set and `AudioAdapter` asserts they agree. Tests are under `test/` and run under
address and undefined-behaviour sanitisers.

## Comparing it with the real one

`tools/compare/evo_compare.py` plays both units the same programs and compares how they sound;
`tools/compare/evo_trigger.py` compares **when they trigger**: every Trigger Select with a key alone, the sequencer alone and
overlapping keys while it runs, every Key Mode, and how long a step's gate is. Each trigger is one blip, Seq 1 on the
pitch says which step it was, and the two lists are paired. `ALONE=1` runs it with the Teensy only.

Wiring since 2026-12-27, all on the core: the Tascam's inputs 1 / 2 are the Evolver's L / R, 9 / 10 the Teensy's **instance B**
(port "Evolver 2"), the Tascam's headphones go to the Evolver's input, its MIDI is on the ESI RoMIO. `evo_state.py` stores both
edit buffers and the Evolver's main parameters before a run and puts them back.
The Evolver answers on the RoMIO's **second** output. Keep its level under the Tascam's clipping (gain at 10 %): clipped low notes
read as extra triggers.

What the unit does (measured 2026-12-27, all of it in `Sequencer.cpp` / `Engine.cpp` now, the two lists agreeing to a few ms):

- The sequencer runs from MIDI Start or Continue to Stop in **every** mode; a key alone never starts it. Start takes hold on the
  next clock tick.
- The first key after a start with no key held begins the rows again; later keys do not. In Combo Rst, MIDI Rst and Seq Once Rst every key does.
- Combo: the rows run on unheard while no key is down. A key's release closes the step's gate at once.
- Seq Once: silent after Start until a key; one pass and step 1 once more, then it waits. A key during the pass only gives the note.
- Key Step: stopped, the keys play plainly; started, each key is one step on. A rest does trigger there, with the value before it.
- All: keys and steps share one gate, so a step's end silences a key still held.
- A step's gate is half the Clock Divide; both steps of a swung pair have the same gate.
- On an oscillator's frequency a step is **half** a semitone.
- After all notes off (CC 123) the steps play the oscillators' own frequency, as with Key Off.
- Key Mode Last Retrig does not retrigger on falling back to an older key; Low Retrig and High Retrig do.

Still different: Trigger Select 6 - 9 and 12 (below; no factory program uses them), and Key Step with keys over one another while
it runs (after such a pair the unit was a step further on, and much quieter).

### How it sounds against it

`tools/compare/evo_sound.py run HOST PART OUT` plays both units together and records them: `held0` - `held3` and `seq0`, `seq1` are
88 factory programs, `parts0` - `parts9` one setting at a time from a plain program, `why0`, `why1` the farthest programs with one
section off at a time. `analyse OUT...` prints one table; `model OUT...` plays the same runs through the source as it stands, on
this computer (`evo_model.cpp`), against the recorded unit - so a change can be judged without flashing. Every program is played
twice, which says how far the unit is from itself.

What the unit does (measured 2026-12-27, all of it in the source now):

- **Ring modulation moves the oscillator's level**: level + amount x the other wave, kept within 0 - 1. At level 100 only the other
  wave's lower half is heard. The digital levels are plain multiplications.
- **FM** is 0.1061 octaves a step, taken from the other wave before the converter's smoothing. Pitch is a note number of 0 - 127:
  swung past note 128 it starts again from the bottom, which is the sound of FM above 30 or so.
- **1.77 semitones a step** is the filter's one scale: Env Amount, Filter Velocity, Key Amount and L/R Split. Split opens the left
  and closes the right by that much each. The cutoff has no floor within hearing.
- **Every sustain, Filter Key Amount and VCA Velocity** are bent: 0.775 a step up to 72, twice as steep from there to 100.
- **Key Off takes the filter off the keyboard too**, not only the oscillators; Transpose does not move the key tracking.
- **The amplifier** is a little under its control in the middle (50 is -7.1 dB) and shuts faster than it below 10.
- **Modulated envelope times** run backwards: up is shorter, 50 steps for the attack and 100 for decay and release.
- **Delay times** are whole samples, and from setting 110 up 1000 of them a step. A modulation moves the *setting*, backwards, 50 steps
  at full; the taps do not dull what goes round (0.13 dB a trip at Feedback 1 100, at 1 kHz and at 8 alike).
- **Distortion** from 2 up has a two-pole lowpass at 5.9 kHz behind it.
- **The tuned loop** passes the whole band, does not invert, and is 68 us short of its note.
- A modulation of the **resonance** reaches 72 steps at full; the filter sings from 88.
- The first note after a whole edit buffer is loaded starts with the analog oscillators standing still for 16 ms. Stored programs do
  not do it, so it is left out.

Still apart: which note a howling loop settles on, FM above 40 on high notes in its fine lines, and programs with the external input up.

## What is not done

As of 2026-12-27:

- **The external-input triggers.** Trigger Select's Ext Env, Ext Seq and Ext
  Once behave as their MIDI and Seq counterparts (the unit itself stays silent in them without an input signal, but
  for one trigger at a start in Ext Once), and External Input Mode 3
  (left audio, right control) as stereo. The manual here (2002) stops at
  Trigger Select 0 - 5 and Input Mode 0 - 2, so how the later OS triggers from
  the input - its threshold, which side - wants the later manual or a
  measurement before it is written.
- **The other main parameters** (SysEx `0x09`): only 2, 3 and 7 are held. The
  rest - MIDI channel, fine tune, the master tempo, poly chain mode - wait for a
  check of their numbering against the unit's own Main Parameter dump (`0x0E`),
  and a request for that dump is not answered here.
- **The scalings that are a reading, not a measurement**: the destinations 50
  and 64 - 68 (Filter 1 / 2 as the both-sides ones, Distortion a unit for its
  99 steps), Env 3 Velocity
  (added to its envelope's amount as Filter Velocity is), the Tempo row (a
  beat a minute a step) and the MIDI rows (0 - 100 to 0 - 127). Each is a
  `../../limbs/evolver/tools/compare` run away from being measured.
- The **hack** is inferred rather than documented. The range is the argument:
  on a 16-bit word, one bit per step leaves two bits and four amplitude steps
  at 14, which is both as rude as the name promises and exactly as far as the
  control goes - and masking the bottom bits off is one AND or one shift, which
  is what "hack" describes. It truncates rather than rounds, because a shift
  does, which leaves the error one-sided. Worth an A/B against the hardware.
- The **filter is not a PA397 model**, only a believable OTA cascade of the
  right topology, fitted where it was measured. See above for what it would take.
- **The poly chain rule** (`PolyChain::assign`, which notes a unit in a chain
  takes) is self-consistent but unchecked against two hardware units chained.
- The **PPG tables** are placeholders; no program reaches PPG mode, so nothing
  plays them.

## Sources

Architecture and all parameter numbering from the *Evolver Operation Manual*
(Dave Smith Instruments, preliminary, 26 August 2002), §Main Parameter Data,
§Program Parameter Data and §Packed Data Format.
