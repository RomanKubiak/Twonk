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
> 52.00 / 55.00 / 60.00 / 64.00.
> **Only one voice currently fits**: see *Measured load*. The DSP voicings (BBD
> coefficients, drive models, resonance) are still first-order `TODO`s.

## Build

```sh
odyssey/build.sh                 # Release -> build/odyssey.uf2
odyssey/build.sh debug
odyssey/build.sh shell           # shell inside the build container
odyssey/flash.sh                 # flash a board on this machine
odyssey/flash.sh atom@groovecan  # flash the board attached to that host
```

Flashing needs no BOOTSEL button: [UsbReset.cpp](src/UsbReset.cpp) adds the
picotool reset interface, so `flash.sh` asks the running firmware to reboot into
BOOTSEL and then loads. (Two steps, because picotool only scans Raspberry Pi
VIDs by default and the board changes identity in between.) The USB serial
number is the chip id, which is what picotool tracks across the reboot. Hold
BOOTSEL while plugging in only when the board runs firmware without the reset
interface.

Same pinned-podman model as `pico/`. The container uses Pico SDK 2.1.1 with the
`tinyusb` submodule (`PICO_SDK_TAG` in [Containerfile](Containerfile)); run
`odyssey/build.sh image` after changing it.

## Voice (modelled on the ARP Odyssey)

```
 VCO1 ─┐        ┌─ ring mod ─┐
 VCO2 ─┼ mixer ─┤            ├─> VCF 24 dB/oct LP (self-osc) ─> HPF ─> VCA ─> drive ─┐
 SUB  ─┤        └─ noise ────┘            ^cutoff          gain^                      │
 NOISE┘                                   │                 │                        ▼
                                     mod matrix       ADSR / AR gate         output route L/R/stereo
```

Each voice is one class, [`Voice`](include/Voice.hpp), composing:

- [`Osc`](include/Osc.hpp) — VCO1/VCO2 saw↔pulse morph with PWM, tune/octave,
  VCO2 hard-sync and LFO range (band-limited PolyBLEP).
- **SUB** — a square paired to VCO1 at **−1 or −2 octaves**, carrying VCO1's
  pitch modulation (an addition to the original Odyssey; in `Voice::render`).
- Ring mod (VCO1 × VCO2) and white/pink noise into the audio mixer.
- [`Filter`](include/Filter.hpp) — 24 dB/oct resonant ladder low-pass that
  self-oscillates near full resonance, then a static high-pass.
- [`Env`](include/Env.hpp) — ADSR + AR; the **VCA** follows the ADSR or a gate.
- [`Lfo`](include/Lfo.hpp) — LFO + sample & hold, routed through an 8-slot **mod
  matrix** (sources: ADSR, AR, LFO, LFO-square, S&H, keyboard, velocity,
  mod-wheel; destinations: VCO1/VCO2 pitch, VCO1/VCO2 PWM, cutoff, VCA, LFO
  rate). The patch model is [`Patch`](include/Patch.hpp).

### MIDI sync (the two additions you asked for)

- **LFO → MIDI clock sync.** A voice's LFO can free-run or lock to the incoming
  MIDI clock at a chosen division (`Lfo::renderSynced`, driven by the clock
  phase in [`Engine`](include/Engine.hpp)).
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
firmware problem from an analogue one. [tools/notes.sh](tools/notes.sh) plays a
looping arpeggio (or `drone`) for probing the wiring.

CC 27 and 28 are the end-to-end check on the audio path: 75 means the I2S clock
paces the DMA at the right rate, and 7 means all three pads are moving (DIN only
moves when the audio is non-zero, so it reads 3 in silence).

## Measured load

On the board, 150 MHz, one block of 64 frames every 1.33 ms:

| | share of real time |
|---|---|
| chorus | 13 % |
| BBD delay (in PSRAM) | 13 % |
| **one voice** | **45 %** |

So today **one voice fits** (72 % total) and two do not. The effects are cheap;
the voice is the problem. Every sample re-evaluates the pitch, the filter
coefficient and the envelope rates from scratch - several `exp2`s, a tan
pre-warp and a `tanh` per sample per voice. The fix is to run modulation and
coefficient updates at a control rate (every 8-16 samples) and leave only the
oscillators, filter and VCA in the per-sample loop; that should bring a voice
near 15 % and let all four run. Until then set `voiceCount` in
[Config.hpp](include/Config.hpp) to 1.

[Fast.hpp](include/Fast.hpp) already replaced the libm calls on that path
(`powf`, `tanf`, `tanhf`, `sinf`) with approximations accurate to 0.002 cent on
pitch, which alone took a voice from 74 % to 45 %.

## Multitimbrality

`voiceCount` (default **4**, in [Config.hpp](include/Config.hpp)) independent
monophonic voices, each with its own patch and MIDI channel: voice *n* listens
on MIDI channel *n + 1*. See *Measured load* for what actually fits today.

## Effects

- **Per-voice distortion** ([`Drive`](include/Drive.hpp)) — `clip`, `diode`,
  `germanium`, **RAT**, **Big Muff** models with a tone tilt and DC blocker
  (`TODO`: calibrate the voicings).
- **BBD delay (A-188-1 model)** ([`Bbd`](include/Bbd.hpp)) — anti-alias input
  LP, a bucket-brigade line whose clock sets the delay time (darkens + adds BBD
  hiss as it lengthens), reconstruction LP, feedback, **stereo / ping-pong**.
  Buffers live in the **8 MB PSRAM** ([`Psram`](include/Psram.hpp), up to 1.5 s
  stereo).
- **Stereo chorus** ([`Chorus`](include/Chorus.hpp)) — three modulated taps
  spread across L/R.

## Mixer & output

[`Mixer`](include/Mixer.hpp) routes each voice to the **left**, **right**, or
**stereo** bus with a level and pan; overlapping voices sum. The chorus and BBD
delay are global sends. [`Audio`](include/Audio.hpp) drives I2S (16-bit stereo,
48 kHz) via a PIO master + ping-pong DMA, rendering one `audioBlock` at a time
from the DMA IRQ on **core 1**; **core 0** runs USB ([Main.cpp](src/Main.cpp),
[i2s.pio](src/i2s.pio)). The whole program runs from SRAM
(`pico_set_binary_type(copy_to_ram)`), so XIP stalls never reach the audio IRQ.

## I2S frame size

The PCM5102A is clocked at **64 BCK per frame** (32 bits per channel, the
16-bit sample in the top half), not 32. With SCK tied low the DAC runs its
internal PLL off BCK, and at 32 BCK per frame it misreads the stream: a 1 kHz
sine came back as a full-scale buzz at 2 kHz, rising to 4 kHz as the amplitude
rose - the word boundary landing in the wrong place, so the samples overflowed.
At 64 BCK the same tone reproduces at 1000.1 Hz at every level.

## Wiring the PCM5102

See **[docs/pcm5102-wiring.svg](docs/pcm5102-wiring.svg)**. Summary:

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
[Proto.hpp](include/Proto.hpp). If the host never opens the bulk interface,
everything still works over MIDI ([`Midi`](include/Midi.hpp),
[`Link`](include/Link.hpp), [UsbDescriptors.cpp](src/UsbDescriptors.cpp)).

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
docs/               pcm5102-wiring.svg
```

## Next steps (the `TODO`s)

1. **Get a voice under ~15 %**: move modulation and coefficient updates to a
   control rate and keep the per-sample loop to the oscillators, filter and VCA
   (see *Measured load*). This is what blocks running 4 voices.
2. The analogue path into the Pi is in heavy overload: a tone the DAC emits at
   about 4 mVrms already records as a hard square, so there is roughly +50 dB in
   front of the ADC. Nothing to fix in firmware - the DAC wants a **line** input.
3. Calibrate the drive voicings and the BBD filters against the real circuits.
4. Define the bulk-link telemetry frame (scope/meters) and the core-side driver.
5. Replace the placeholder USB VID:PID (0xCAFE:0x4005) before any release; it is
   also why `flash.sh` passes `--vid/--pid` to picotool.
6. Harden the cross-core handoff: control (core 0) mutates the same voices the
   audio IRQ reads (core 1). Word-sized writes are benign, but note-on/off and
   clock retrigger should go through an SPSC command queue (see
   `core/include/SpscQueue.hpp` for the pattern used elsewhere).
