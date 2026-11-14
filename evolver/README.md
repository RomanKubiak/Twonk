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

Scaffolding. It builds, it links, it makes a sound, and the host tests pass -
but most of the instrument is not written yet. The table below is the honest
account; see *What is not done*.

| part | state |
|---|---|
| SysEx packed MS-bit format | done, checked against the manual's byte counts |
| Program parameter numbering (0 - 127) | ids and ranges tabulated |
| Poly chain note distribution | written, **rule unverified against hardware** |
| Analog oscillators 1 and 2 | band-limited saw/triangle/pulse, hard sync 2 -> 1 |
| Digital oscillators 3 and 4 | cross FM and ring modulation, placeholder waves |
| PPG wavetable mode | sweep and stepped, placeholder tables |
| Lowpass, 2 and 4 pole, per channel | runs, self-oscillates at four |
| Modulation matrix | 25 sources, 56 destinations, 4 slots plus the built-ins |
| Tuned feedback loop, with grunge | runs, and sings at the pitch it is set to |
| Delay, four taps | runs, with both feedback paths |
| Diode distortion, before or after | runs |
| Output and input hack | runs, as a quantiser - **a guess at what it is** |
| Stereo external input | routing, level, hack, peak and follower |
| Stereo path | real, from the oscillators down |
| Sequencer, glide, shape sequencing | not started |

## The instrument being simulated

Four oscillators, and the stereo split starts at them rather than at the end:

- **Oscillator 1** is analog, hardwired to the **left** channel; **2** is analog,
  hardwired to the **right**. Sawtooth, triangle, a saw/triangle mix, or pulse,
  and oscillator 2 can hard-sync oscillator 1.
- **Oscillator 3** is digital, hardwired **left**; **4** is digital, hardwired
  **right**. Each reads one of 128 Prophet VS waveshapes, and either can FM or
  ring-modulate the other, both at once if you like.

So the left channel is oscillators 1 and 3, the right is 2 and 4, and the two
sides never meet inside a voice. That is the instrument: an Evolver summed to
mono is not one.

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

## The delay, and how many taps it has

The block diagram says four multi-tap delay lines. The operation manual
documents three tap times and levels, and its modulation destination table
lists `Dt1` to `Dt3` with a `DtA` alongside. Four are built, because that is
what the diagram says and it costs nothing to carry; the fourth simply has no
parameter number until the two accounts are reconciled against real hardware.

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

`docs/program-parameters.txt` is the parameter list as the manual prints it.

**The waveshapes should come from your Evolver, not from us.** The ROM shapes
are Prophet VS waves; the right way to fill `WaveBank` is a waveshape request
(SysEx `0x0B`) per shape and keep what comes back, which also sidesteps shipping
somebody else's ROM. Until that is wired up the bank holds a harmonic series so
the shape control does something audible.

> If you still have the Ctrlr panel you wrote for the Evolver, its encoding
> helpers are worth diffing against `SysEx.cpp` - I could not find it from here
> and worked from the manual instead. A link would be useful.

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

## Memory, and what PSRAM would buy

Everything is sized to fit a Teensy 4.1 with nothing added. As built:

```
RAM1: 29,944 code, 10,912 variables       480 KB free for locals
RAM2: 392,864 variables                   131 KB free
```

The delay line and the two waveshape banks are what fill RAM2. Nothing
allocates: `Delay` is handed its memory and the banks are fixed arrays, so the
audio interrupt never waits on a heap.

Fitting PSRAM (either on the Teensy's own pads or on the audio shield) would
buy, in order of usefulness:

1. **A long delay.** The line is 0.74 s now because 2 s of stereo float is
   706 KB. The hardware's delay has three taps; all three want room.
2. **More PPG tables.** `ppgTableCount` is 8, where a PPG carried about thirty.
   Only the constant has to change.
3. **Full-rate waveshapes** rather than 128-sample tables.

## Building

```sh
evolver/build.sh             # host tests - no board needed
evolver/build.sh firmware    # Teensy 4.1 firmware through PlatformIO
evolver/build.sh upload      # build and flash an attached Teensy
```

The DSP has no Arduino in it on purpose, so all of it builds and runs on the
host; only `src/teensy/` needs the board. Tests are under `test/` and run under
address and undefined-behaviour sanitisers.

## What is not done

- The **sequencer** - 16 steps, four parallel rows against one length, with row
  one setting the length and the rests. It is also a modulation source four
  times over, so the matrix has holes where it will go.
- **Glide**, and **shape sequencing** on the digital oscillators.
- Decoding a program dump into a `Patch`. `SysEx.cpp` gets the bytes out
  intact; turning those 128 numbers into the patch structs is the next job, and
  it is what makes a program from the hardware audible here.
- The **hack** is a guess. The hardware gives 15 steps and describes them only
  as trashing the signal; fifteen steps of something that coarse is almost
  certainly bit depth, so that is what it is until somebody listens to both.
- The **highpass** is a plain subtraction from the lowpass rather than its own
  four-pole filter, and the manual and the block diagram disagree about whether
  it is analog or digital.
- Any **measurement against the real instrument**. Nothing here has been
  compared to the Evolver on the bench. The filter is a plausible four-pole
  cascade, not a Curtis model; the oscillators are band-limited, which the
  hardware's may not be in the same way. Every one of these is a guess until it
  is put beside the real thing - which, conveniently, is the whole point of
  building it to chain.

## Sources

Architecture and all parameter numbering from the *Evolver Operation Manual*
(Dave Smith Instruments, preliminary, 26 August 2002), §Main Parameter Data,
§Program Parameter Data and §Packed Data Format.
