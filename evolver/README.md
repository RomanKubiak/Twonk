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
| SysEx packed MS-bit format | done, and checked against the manual's byte counts |
| Program parameter numbering (0 - 127) | ids and ranges tabulated |
| Poly chain note distribution | written, **rule unverified against hardware** |
| Analog oscillators 3 and 4 | band-limited saw/triangle/pulse, hard sync |
| Digital oscillators 1 and 2 | phase and banks in place, placeholder waves |
| PPG wavetable mode | sweep and stepped, placeholder tables |
| Lowpass filter, 2 and 4 pole | runs, self-oscillates at four |
| Envelopes, LFOs | run, but nothing is routed through the mod matrix |
| Stereo path | real: one mix, two filters, two amplifiers |
| Delay | one tap of the hardware's three |
| Sequencer, mod matrix, feedback, distortion | not started |

## The instrument being simulated

Four oscillators into a **stereo** analog path. Oscillators 1 and 2 are digital,
reading Prophet VS waveshapes, with FM and ring modulation between them; 3 and 4
are analog, with pulse width and hard sync. The mix then splits: each side has
its own Curtis lowpass, switchable between two and four poles and
self-oscillating at four, its own amplifier, and its own share of the effects.

The stereo path is the point of the instrument, so it is the shape of
`Voice`: the oscillator mix is summed once and the two sides only part company
at the filters. Anything that collapses them to mono has thrown the Evolver
away.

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

- The **mod matrix**. The LFOs and envelopes run and are configured, but nothing
  is routed: `Voice::updateControls` reads the filter envelope and ignores the
  rest. Every destination table in the manual is still to be written.
- The **sequencer** - 16 steps, four parallel rows against one length, with row
  one setting the length and the rests.
- **FM and ring modulation** between oscillators 1 and 2, and the analog
  **feedback** path, the **distortion** and the **grunge** switch.
- Taps two and three of the delay.
- Decoding a program dump into a `Patch`. `SysEx.cpp` gets the bytes out
  intact; turning those 128 numbers into the patch structs is the next job, and
  it is what makes a program from the hardware audible here.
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
