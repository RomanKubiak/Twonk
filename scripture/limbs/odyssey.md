# odyssey/ — multitimbral ARP-Odyssey-style synth (RP2350B)

Firmware **scaffold** for the Waveshare **Core2350B** (RP2350B + 8 MB PSRAM +
16 MB flash). A multitimbral synth whose per-voice routing, modulation,
oscillator shapes and filter are modelled on the **ARP Odyssey**, plus a sub
oscillator, a BBD delay modelled on the **Doepfer A-188-1**, a stereo chorus and
per-voice distortion. Audio comes out an **I2S PCM5102** DAC; all control
arrives over **USB** from the rpi3b `core/` engine.

C++17, following [STYLE_STATE.md](../STYLE_STATE.md): public headers in
`include/`, implementations in `src/`, PascalCase types/files, lower-camelCase
members and methods, and Doxygen `///` comments.

> Status: **built, flashed and running on the board.** Confirmed on hardware:
> USB-MIDI enumerates, 8 MB of PSRAM is detected *and* verified by a read/write
> test, I2S clocks at exactly 48 kHz (75 blocks of 64 frames per 100 ms), all
> three I2S pads toggle, and a note produces signal at the engine output.
> **Sound out of the PCM5102 is confirmed**: recorded back through the Pi, a
> 1 kHz test tone measures 1000.1 Hz and the arpeggio's notes land on MIDI
> 52.00 / 55.00 / 60.00 / 64.00. **Level is confirmed too**, which the pitch
> check missed for a while: the output follows the test tone 6 dB for 6 dB and
> MASTER to within a few tenths of a dB - see *I2S frame size*.
> **All four voices run** at 77 % of real time, 83 % with the chorus and 96 %
> with the BBD delay as well: see *Measured load*. The DSP voicings (BBD
> coefficients, resonance) are still first-order `TODO`s; the drive models no
> longer are - `RAT`, `MUFF` and `FOLD` come off swept circuits, see
> *Drive models*.

## Drive models

`NONE CLIP DIODE GERM RAT MUFF FOLD`. The first four are drawn curves. The last
three were each netlisted in ngspice from a schematic, swept, and the result
fitted to something that fits in the sample loop:

| model | taken from | fit against the sweep |
|---|---|---|
| `RAT` | the GGG *Rodent*, a replica of the LM308 ProCo RAT (version B) | clipper within 14 mV |
| `MUFF` | Sovtek "green Russian" Big Muff v7C, from Kit Rae's trace | stage within 12 mV |
| `FOLD` | this project's own [wavefolder](../../wavefolder) module | knee within 42 mV |

The reason these carry filters and not just curves: a memoryless curve cannot
tell a RAT from a Big Muff. Saturators in series collapse into another
saturator - the shaper that used to be called `bigMuff` here was within 0.043 of
a plain `tanh(2.671x)` over its whole range. What separates the real pedals is
where the filtering sits around the clipper.

- **RAT.** The gain leg is two RC branches to ground (560R+4.7uF, 47R+2.2uF), so
  gain climbs from 1 below 60 Hz to 2300 above 1.5 kHz. That pre-emphasis is the
  pedal. The 1N914s then shunt *to ground* through 1k after the op-amp - a hard
  clip against a stiff source. `tone` is the FILTER pot into 3300 pF.
- **MUFF.** Two transistor stages, each clipping in its own *feedback* path
  (2x 1N914 in series with .047uF, base to collector) - soft, and frequency
  dependent. Each stage measures as a band-pass: 22.6 dB at 381 Hz, -3 dB at
  63 Hz and 2.3 kHz. The tone stack is a treble leg from 1855 Hz against a bass
  leg to 796 Hz, so the middle of the pot is the *quietest* setting. That mid
  scoop is the signature, and `test_drive` checks for it.
- **FOLD.** Eight half-wave rectifiers turning on at taps of a 2.5 V reference
  (+/-0.5, 1.0, 1.5, 2.0 V), summed 51k against a 100k direct path, so each fold
  tips the slope by -1.96 and the curve zig-zags. Knees are soft because each
  stage takes feedback before its output diode, leaving the 1N4148 drop
  uncompensated.

> The module this last one is modelled on does not actually fold. Simulated from
> its own netlist, every stage is an inverting rectifier feeding one inverting
> summer, so each fold can only drive the slope further negative - it runs +1 to
> about -6 and rails, with no reversal anywhere. Alternate stages have to reach
> the summer with opposite sign. The model implements what the board was for.

Cost, three voices all on the same model, measured on the board (CC 20):

| | NONE | CLIP | GERM | FOLD | RAT | DIODE | MUFF |
|---|---|---|---|---|---|---|---|
| load | 54.6 % | 68.0 % | 71.7 % | 78.3 % | 80.4 % | 80.6 % | 83.0 % |

The block rate holds at 75 per 100 ms throughout, so nothing underruns even at
the worst of these - and the two circuit models cost no more than `DIODE`, which
was already here.

## Build

```sh
limbs/odyssey/build.sh                 # Release -> build/odyssey.uf2
limbs/odyssey/build.sh debug
limbs/odyssey/build.sh shell           # shell inside the build container
odyssey/flash.sh                 # flash a board on this machine
odyssey/flash.sh atom@twonk  # flash the board attached to that host
```

Flashing needs no BOOTSEL button: [UsbReset.cpp](../../limbs/odyssey/src/UsbReset.cpp) adds the
picotool reset interface, so `flash.sh` asks the running firmware to reboot into
BOOTSEL and then loads. (Two steps, because picotool only scans Raspberry Pi
VIDs by default and the board changes identity in between.) The USB serial
number is the chip id, which is what picotool tracks across the reboot. Hold
BOOTSEL while plugging in only when the board runs firmware without the reset
interface.

Same pinned-podman model as `pico/`. The container uses Pico SDK 2.1.1 with the
`tinyusb` submodule (`PICO_SDK_TAG` in [Containerfile](Containerfile)); run
`limbs/odyssey/build.sh image` after changing it.

## Voice (modelled on the ARP Odyssey)

```
 VCO1 ─┐        ┌─ ring mod ─┐
 VCO2 ─┼ mixer ─┤            ├─> VCF 24 dB/oct LP (self-osc) ─> HPF ─> VCA ─> drive ─┐
 SUB  ─┤        └─ noise ────┘            ^cutoff          gain^                      │
 NOISE┘                                   │                 │                        ▼
                                     mod matrix       ADSR / AR gate         output route L/R/stereo
```

Each voice is one class, [`Voice`](../../limbs/odyssey/include/Voice.hpp), composing:

- [`Osc`](../../limbs/odyssey/include/Osc.hpp) — VCO1/VCO2 saw↔pulse morph with PWM, tune/octave,
  VCO2 hard-sync and LFO range (band-limited PolyBLEP).
- **SUB** — a square paired to VCO1 at **−1 or −2 octaves**, carrying VCO1's
  pitch modulation (an addition to the original Odyssey; in `Voice::render`).
- Ring mod (VCO1 × VCO2) and white/pink noise into the audio mixer.
- [`Filter`](../../limbs/odyssey/include/Filter.hpp) — 24 dB/oct resonant ladder low-pass that
  self-oscillates near full resonance, then a static high-pass. The four
  sections are solved together with the feedback (zero-delay), so it stays
  stable at any cutoff and resonance; the naive cascade it replaced diverged
  once the cutoff passed about a fifth of the sample rate.
- [`Env`](../../limbs/odyssey/include/Env.hpp) — ADSR + AR; the **VCA** follows the ADSR or a gate.
- [`Lfo`](../../limbs/odyssey/include/Lfo.hpp) — LFO + sample & hold, routed through an 8-slot **mod
  matrix** (sources: ADSR, AR, LFO, LFO-square, S&H, keyboard, velocity,
  mod-wheel; destinations: VCO1/VCO2 pitch, VCO1/VCO2 PWM, cutoff, VCA, LFO
  rate). The patch model is [`Patch`](../../limbs/odyssey/include/Patch.hpp).

### MIDI sync (the two additions you asked for)

- **LFO → MIDI clock sync.** A voice's LFO can free-run or lock to the incoming
  MIDI clock at a chosen division (`Lfo::renderSynced`, driven by the clock
  phase in [`Engine`](../../limbs/odyssey/include/Engine.hpp)).
- **Envelope / S&H retrigger from MIDI.** Envelopes gate on note-on and can
  additionally re-gate on a MIDI-clock division; S&H can be clocked by the LFO
  or the MIDI clock (`Engine::clockTick`).

## Status over MIDI

Debug stdio goes to UART0, which usually has nothing attached, so the synth
reports itself as controller changes on **MIDI channel 16** at 10 Hz. Watch it
with nothing but `amidi -d`, or let `core/` read it:

| CC | meaning |
|----|---------|
| 20 | DSP load, % of real time |
| 21 | voices sounding |
| 22 | PSRAM detected, Mbyte (0 = none, delay disabled) |
| 23 | clk_sys in MHz, halved (75 = 150 MHz) |
| 24, 25, 26 | load share of the voices / chorus / BBD delay |
| 27 | blocks rendered per 100 ms (75 = exactly 48 kHz) |
| 28 | I2S pads seen toggling: bit 0 BCK, 1 LRCK, 2 DIN |
| 29 | output peak of the last block, 0..127 |
| 30 | **in**: 1 kHz test tone level - 0 off, else decibels (127 = full scale, 1 = -75 dBFS) |

CC 30 replaces the whole synth with a 1 kHz sine of a level the firmware picked
exactly, which is how the I2S frame bug below was found and how to tell a
firmware problem from an analogue one. [../../limbs/odyssey/tools/notes.sh](../../limbs/odyssey/tools/notes.sh) plays a
looping arpeggio (or `drone`) for probing the wiring.

CC 27 and 28 are the end-to-end check on the audio path: 75 means the I2S clock
paces the DMA at the right rate, and 7 means all three pads are moving (DIN only
moves when the audio is non-zero, so it reads 3 in silence).

## Measured load

On the board, 150 MHz, one block of 64 frames every 1.33 ms, read off CC 20 and
CC 24-26:

| | share of real time |
|---|---|
| idle, nothing sounding | 1 % |
| one voice | 19 % |
| **four voices** | **77 %** |
| four voices + chorus | 83 % |
| four voices + chorus + BBD delay | 96 % |

The block rate (CC 27) stays at 75 throughout, so nothing underruns. Three
things got it there from the 103 % that four voices used to cost:

- **Control rate.** A voice re-evaluated its pitch, filter coefficient and
  envelope rates for every sample - several `exp2`s, a tan pre-warp and a
  `tanh` each time. Modulation, pitch and coefficients now update once per
  [`controlBlock`](../../limbs/odyssey/include/Config.hpp) (16 samples, a 3 kHz control rate) and
  only the oscillators, filter and VCA run per sample. A voice went from 45 %
  to 19 %, and rendering the same patches with the control block set to 1
  instead of 16 gives output identical to 0.00 dB RMS.
- **Idle effects.** The chorus and BBD each cost 13 % whether or not anything
  was being sent to them, and the per-voice sends default to zero, so a quarter
  of the CPU was producing silence. Both are skipped once their lines have
  emptied, which is also why idle is now 1 %.
- **Cheaper chorus.** Its three LFOs are evaluated once per control block and
  the tap delays interpolated between, halving it to 5-6 %.

[Fast.hpp](../../limbs/odyssey/include/Fast.hpp) had earlier replaced the libm calls on that path
(`powf`, `tanf`, `tanhf`, `sinf`) with approximations accurate to 0.002 cent on
pitch, which alone took a voice from 74 % to 45 %.

The BBD is the one effect still worth attention at 13 %; its delay line lives in
PSRAM and every sample reads and writes it through the XIP cache.

## Multitimbrality

`voiceCount` (default **4**, in [Config.hpp](../../limbs/odyssey/include/Config.hpp)) independent
monophonic voices, each with its own patch and MIDI channel: voice *n* listens
on MIDI channel *n + 1*. See *Measured load* for what actually fits today.

## Effects

- **Per-voice distortion** ([`Drive`](../../limbs/odyssey/include/Drive.hpp)) — `clip`, `diode`,
  `germanium`, **RAT**, **Big Muff** models with a tone tilt and DC blocker
  (`TODO`: calibrate the voicings).
- **BBD delay (A-188-1 model)** ([`Bbd`](../../limbs/odyssey/include/Bbd.hpp)) — anti-alias input
  LP, a bucket-brigade line whose clock sets the delay time (darkens + adds BBD
  hiss as it lengthens), reconstruction LP, feedback, **stereo / ping-pong**.
  Buffers live in the **8 MB PSRAM** ([`Psram`](../../limbs/odyssey/include/Psram.hpp), up to 1.5 s
  stereo).
- **Stereo chorus** ([`Chorus`](../../limbs/odyssey/include/Chorus.hpp)) — three modulated taps
  spread across L/R.

## Mixer & output

[`Mixer`](../../limbs/odyssey/include/Mixer.hpp) routes each voice to the **left**, **right**, or
**stereo** bus with a level and pan; overlapping voices sum. The chorus and BBD
delay are global sends. [`Audio`](../../limbs/odyssey/include/Audio.hpp) drives I2S (16-bit stereo,
48 kHz) via a PIO master + ping-pong DMA, rendering one `audioBlock` at a time
from the DMA IRQ on **core 1**; **core 0** runs USB ([Main.cpp](../../limbs/odyssey/src/Main.cpp),
[i2s.pio](../../limbs/odyssey/src/i2s.pio)). The whole program runs from SRAM
(`pico_set_binary_type(copy_to_ram)`), so XIP stalls never reach the audio IRQ.

## I2S frame size

The PCM5102A is clocked at **64 BCK per frame** (32 bits per channel, the
16-bit sample in the top half), not 32. With SCK tied low the DAC runs its
internal PLL off BCK, and at 32 BCK per frame it misreads the stream: a 1 kHz
sine came back as a full-scale buzz at 2 kHz, rising to 4 kHz as the amplitude
rose - the word boundary landing in the wrong place, so the samples overflowed.
At 64 BCK the same tone reproduces at 1000.1 Hz at every level.

Pitch alone did not prove the stream right, though. With textbook Philips
timing (MSB one BCK after the LRCK edge) this board's DAC latched every bit one
BCK early: it took the previous word's last bit as the sign, so the output
followed only the sample's sign. A 1 kHz tone came out as the same square wave
from 0 dB to -54 dB - still at exactly 1 kHz, which is why the pitch check
passed - and MASTER and LEVEL behaved as on/off switches. FMT measures low and
the channel order shows the DAC is in I2S polarity, so it is not in
left-justified mode; why it latches early is not known (a scope at the module
would say). `../../limbs/odyssey/src/i2s.pio` therefore puts each MSB on the LRCK edge, LRCK low
for left. Measured through a line input: a 6 dB step of the test tone is
6.0 dB at the output, the third harmonic sits near -100 dB, MASTER tracks its
value to within a few tenths of a dB, and a voice routed left comes out left.

Check level, not just pitch: send the test tone (CC 30 on channel 16, 1..127 =
-75.6..0 dB in 0.6 dB steps) at two levels and confirm the output moves by the
difference. A capture input running Windows audio enhancements (Voice Clarity
on a "microphone" endpoint) levels everything to one loudness and hides this
fault, so turn those off first.

## Wiring the PCM5102

See **[odyssey/pcm5102-wiring.svg](odyssey/pcm5102-wiring.svg)**. Summary:

| PCM5102 | Core2350B | notes |
|---------|-----------|-------|
| VIN     | 3V3 (or VBUS 5V) | DAC breakouts regulate on-board |
| GND     | GND       | common ground |
| BCK     | GP2       | `board::pinI2sBck` |
| LCK/LRCK| GP3       | `board::pinI2sLrck` (= BCK + 1) |
| DIN     | GP4       | `board::pinI2sDin` |
| SCK     | GND       | use the DAC's internal PLL |

Module jumpers (GY-PCM5102A): FLT=GND, DEMP=GND, XSMT=3V3 (un-mute), FMT=GND.
GP2/GP3/GP4 are free, low, and clear of the HSTX block (GP12–19). The 8 MB PSRAM
chip-select is GP47 (`board::pinPsramCs`).

## Control from the core (USB)

The Pico enumerates as a **composite USB device**: a standard **USB-MIDI** port
(the baseline — notes, CC, pitch-bend, MIDI clock over ALSA) **plus an optional
vendor bulk interface** for audio-rate modulation that MIDI's 7-bit/rate-limited
model can't carry. The bulk link sends packed 16-bit `LinkSet` frames addressed
by `(voice, Param)`; both transports share the ids in
[Proto.hpp](../../limbs/odyssey/include/Proto.hpp). If the host never opens the bulk interface,
everything still works over MIDI ([`Midi`](../../limbs/odyssey/include/Midi.hpp),
[`Link`](../../limbs/odyssey/include/Link.hpp), [UsbDescriptors.cpp](../../limbs/odyssey/src/UsbDescriptors.cpp)).

Debug stdio is on UART0 (GP0/GP1), since TinyUSB owns the USB device.

## Layout

```
include/            public headers (PascalCase, Doxygen)
  Config.hpp        sample rate, block size, voiceCount, OutRoute, clampUnit
  Board.hpp         PCM5102 + PSRAM pin map (odyssey::board)
  Patch.hpp         the voice patch + enums (OscWave, ModSrc, ...)
  Osc/Env/Lfo/Filter/Voice   the Odyssey voice classes
  Drive/Bbd/Chorus/Mixer     effects + routing
  Fast.hpp          cheap exp2/sin/tanh/tan for the per-sample path
  Psram.hpp         8 MB QSPI PSRAM (static class)
  Engine.hpp        voices + FX + mixer + MIDI clock; control dispatch
  Audio.hpp         I2S PIO master + ping-pong DMA
  Midi/Link/Proto   host control (USB-MIDI + optional bulk)
src/                implementations (one .cpp per header) + Main.cpp
  Dsp.cpp           compiles Osc/Env/Lfo/Filter/Drive/Voice as one unit so the
                    per-sample calls between them inline
  UsbReset.cpp      picotool reset interface (reflash over USB)
  i2s.pio           I2S PIO program
  usb/tusb_config.h TinyUSB config (lowercase: external contract)
boards/             Pico SDK board header for the Core2350B
```

## Next steps (the `TODO`s)

1. The analogue path into the Pi is in heavy overload: a tone the DAC emits at
   about 4 mVrms already records as a hard square, so there is roughly +50 dB in
   front of the ADC. Nothing to fix in firmware - the DAC wants a **line** input.
2. Calibrate the drive voicings and the BBD filters against the real circuits.
3. Define the bulk-link telemetry frame (scope/meters) and the core-side driver.
4. Replace the placeholder USB VID:PID (0xCAFE:0x4005) before any release; it is
   also why `flash.sh` passes `--vid/--pid` to picotool.
5. ~~Harden the cross-core handoff.~~ Done: control arriving on core 0 is
   posted to an [SPSC queue](../../limbs/odyssey/include/SpscQueue.hpp) as a
   [Command](../../limbs/odyssey/include/Command.hpp) and applied by the audio core in
   `Engine::drain()` before each block, so the voices, patches and clock are
   touched by core 1 alone. Events land on a block boundary (1.3 ms), which the
   MIDI clock compensates for by timestamping each pulse as it arrives.
   `Engine::droppedCommands()` should stay at zero.

## Reference documents

- [odyssey/pcm5102-wiring.svg](odyssey/pcm5102-wiring.svg): wiring the PCM5102 DAC to the Core2350B.
- [odyssey/ARP Odyssey Service Manual.pdf](<odyssey/ARP Odyssey Service Manual.pdf>): the original synth's service manual.
- [odyssey/4027.pdf](odyssey/4027.pdf)
