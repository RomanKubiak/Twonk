# twonk mixer

A 16-in, 16-out mixer and effects unit for the hardware synths (Oddy, the Evolvers, XIAO, the
Prophet VS to come), on a **Teensy 4.1 with PSRAM** and **two stacked 8x8 audio boards**
([palmerr23/Teensy8x8AudioBoard](https://github.com/palmerr23/Teensy8x8AudioBoard), four
TLV320AIC3104 codecs each), and a **16 x 16 USB audio interface** for the core (UAC2, the card
"twonk mixer", manufacturer "twonk"). The core sets it over USB MIDI.

The interface runs on the Teensy's own audio clock, next to the Tascam's: the core keeps the
Tascam as its clock and resamples the mixer's channels to it. A second unit like this one (its
own Teensy and two boards) is a second card, resampled the same way, so the two need no clock
line between them.

| over USB | |
|---|---|
| from the core | 16 channels into strips 17 - 32: full channel strips (EQ, compressor, fader, pan, sends), into the main mix as stereo pairs by default |
| to the core | outputs 17 - 32: analogue inputs 1 - 16 as they come in (before invert, EQ, compressor, fader) by default; any source can be routed there |

| per strip | EQ (low shelf, mid peak, high shelf), compressor, invert, fader, pan, mute, solo, PGA (the codec's analogue gain), four sends (delay, reverb, aux 1, aux 2; before or after the fader) |
|---|---|
| buses | stereo delay (10 s in PSRAM, ping-pong, damping, feedback into the reverb), reverb (eight-line FDN), aux 1 and 2 for outboard effects |
| outputs | each plays any of: main L/R, aux 1/2, the delay or reverb returns, any strip as it comes in, before or after its fader |
| default outputs | 1-2 main, 3-4 aux sends, 5-6 reverb, 7-8 delay, 9-16 inputs 1-8 before their faders (stems); USB 1-16 analogue inputs 1-16 as they come in |

## Preparing the two boards

From the board's *Technical Notes* and *Commissioning Notes* (V1.0, 2025):

1. **Address jumpers: the only change the two boards need.** Each board's PCA9546 I2C mux
   must have its own address. Set it with the three solder jumpers **A0, A1, A2** near the
   end of the Teensy headers, in the area marked "T4.1 Overhang". Each jumper has three pads:
   bridge the centre pad to the pair **nearest the Ax label for 0**, or to the opposite pair
   for 1. The boards come with all three open. Don't leave any open: a floating address pin
   gives an undefined address.

   | board | A2 | A1 | A0 | mux address | channels |
   |---|---|---|---|---|---|
   | first | 0 | 0 | 0 | 0x70 | 1 - 8 |
   | second | 0 | 0 | **1** | 0x71 | 9 - 16 |

   Channels go by address, lowest first. Which board is on top doesn't matter.
   **Bridge the jumpers before the Teensy goes on.** On the board that carries the Teensy, a
   4.1 covers them.

2. **Nothing to cut for 16x16.** The DI/DO 0R jumpers on the back stay as they come; they
   are only re-routed for boards 3 and 4 (32x32). Both boards share one TDM line: each codec
   only drives its own slots and goes Hi-Z otherwise. The 47 ohm clock resistors and the
   3.3k I2C pull-ups (R4 on SCL, R6 on SDA) are right for two boards; only four boards would need changes.

3. **Headers.** Use the supplied long-pin 14-pin female headers on both boards so the Teensy
   signals pass through, and stack on 12 mm x M3 spacers. The 5x2 power header (long-pin
   female, mounted on the **back**) only needs to pass through if V+/V- are used (the
   amplified wing boards). The expansion header does not need connecting between boards.

4. **The Teensy 4.1 on the top board.** The board is laid out for it: its extra length lies
   over the "T4.1 Overhang" area (the address jumpers and the 3.3 V regulator U1).
   - Leave the 4.1's pins 24-41 **without headers**, or trim them. Pins hanging down there
     would land on U1 and the jumper pads.
   - The PSRAM chips on the 4.1's underside sit over that area. With the Teensy in the
     female headers there is about 8 mm of space and the chips are under 2 mm tall, so they
     fit. Check that nothing touches before powering up.

5. **Power.** About 100 mA per board plus the Teensy, around 350 mA in all: USB is enough.
   Use the POWER header (and cut the Teensy's VUSB-VIN pad, as PJRC describes) only with
   more boards or the -5 V converter loaded.

6. **Polarity.** The board's outputs are phase-reversed (the notes say to swap the output
   pins). The firmware negates every output instead (`outputsInverted` in `Main.cpp`), so
   wire the wings as labelled. Inputs run differential (the firmware sets this), even for
   unbalanced sources, as the notes advise; on single-ended wings leave the negative input
   pins unconnected.

7. **Build check:** the AMS1117 regulators, the clock buffers under the Teensy and the I2C
   mux are sometimes fitted rotated on JLCPCB-assembled boards. Check their pin 1 before
   powering up.

## The jacks

[body/hardware/io16.md](../body/hardware/io16.md): a board with 16 mono inputs and 16 mono outputs, the
parts each needs, and the eight ribbons to the two audio boards.

## The serial port

The firmware says what it finds at power-on, and takes commands. On the core the console service
(`twonk-mixer-console`) keeps it in the journal: `journalctl -t mixer`. Send a command from the build host
with `mixer/build.sh debug atom@twonk scan`, or on the core with
`echo scan > /dev/serial/by-id/usb-twonk_twonk_mixer_*`.

At power-on, in order:

| Line | Says |
|---|---|
| `setup: twonk mixer, built ...` | the firmware's build, the Teensy, its temperature; then why it started |
| `i2c lines:` | the voltage SDA and SCL rest at, and how fast they rise. A powered board pulls them to about 3.2 V; near 0 V: no board in contact, no power on it, or a chip holding the line - a second line then says which: OPEN (a bad contact or joint, no pull-up) or HELD LOW (a short, or a chip) |
| `reset: mux 0x71 answers before, silent while held, answers after` | the reset line (pin 22) reaches that board. ANSWERS while held: it does not |
| `i2c scan at 400 kHz: 0x71 20/20` | who answers, and how often of 20. A device answers every time; answers by chance are only counted, and mean SDA is disturbed. Again at 100 kHz: a bus that only works there is marginal |
| `board 0x71 (A2 A1 A0 = 0 0 1): mux 20/20, codec 1 ok, ...` | each board, and each of its codecs through the mux. 0x70 and 0x71 always have a line |
| `codec 1 (ch 1- 2): TDM offset 1, ADC L on ...` | each codec's registers read back after the set-up |
| `setup: ok - 1 board(s), 4 of 4 codecs up` | ok only when every codec holds what it was given |

Until 2026-12-15 the "ok" came from the codec library, whose `enable()` says true whatever
happens, and the scan asked each address once, so it listed glitches (0x23, 0x2D, 0x2E...) as devices.

Every 5 s a status line: the CPU, the boards found at the start and those that answer now, the
codecs. A board that stops answering, or starts, gets a line of its own.

| Command | Does |
|---|---|
| `scan` | the I2C lines, the bus and the boards again; the audio goes on |
| `codecs` | every codec's registers |
| `levels` | a second of each analogue input as the TDM link delivers it: peak, rms, DC. STILL: the slot never changes, so no codec converts there (a working one always has a little noise) |
| `t3` | a 440 Hz tone at -20 dBFS on analogue output 3 for 3 s instead of what it plays, and the inputs' levels meanwhile: with a cable from an output to an input, the whole path |
| `reset` | resets the boards and sets them up again, for a board plugged in or changed; the outputs drop out meanwhile |
| `quiet` | the status line off, and on again |

The first letter is enough; `?` lists them. Any other line is passed over: Linux opens a serial
port with its echo on, and the mixer's own lines come back to it.

**One board found with two plugged in:** the same address on both (they answer as one, and nothing
on the bus tells them apart), an address jumper left open, or no power or a wrongly fitted mux on
one. Plug each in alone: its `board 0x7n` line is its address.

## Building

```sh
mixer/build.sh                                  # host tests (DSP, SysEx) - no board needed
mixer/build.sh firmware [teensy41|teensy41_48k] # 44.1 kHz by default: the rate the board library was tested at
mixer/build.sh upload [ENV]                     # flash a Teensy attached here
mixer/build.sh upload-on atom@twonk [ENV]   # build here, flash the Teensy on the core
```

The firmware builds on the Teensy platform 5.0.0 (Teensyduino 1.59) with the multichannel USB
audio core files in [usbaudio/](mixer/usbaudio.md), laid over a copy of the framework's core at
build time; the installed framework is left alone, and the other projects keep their platform.

Bring the boards up at 44.1 kHz first. `teensy41_48k` matches the Evolver's rate, but the
codec library's author lists 48 kHz as implemented and untested. The mixer runs at either.

## Control (USB MIDI, the port named "twonk mixer")

SysEx `F0 7D 67 6D <command> ... F7`; see [../../brain/mixer/include/Protocol.hpp](../../brain/mixer/include/Protocol.hpp). The
parameters, their ranges and defaults are in [../../brain/mixer/include/MixerSpec.hpp](../../brain/mixer/include/MixerSpec.hpp),
shared with the core.
- **SET** carries a target, a parameter and a 14-bit value, and is echoed back.
- **DUMP** returns every value.
- **STORE** keeps the settings in EEPROM for the next power-on.
- **Meters** come back about 30 times a second: input and output peaks, and each
  compressor's gain reduction. They are sent only for 5 s after the last message from the
  core, so a page showing them sends HELLO about once a second; nobody listening means no
  MIDI traffic.

Any MIDI controller also works: input *n* listens on MIDI channel *n* for CC 7 (fader),
CC 10 (pan), CC 91 (reverb send) and CC 93 (delay send).

## Memory

As built (2026-12-10, 32 strips and the USB channels): RAM2 448 KB (the reverb's lines, the
work buffers, a short delay used when there's no PSRAM), 76 KB free. PSRAM: 3.84 MB for the
10 s stereo delay. Without PSRAM the delay is 0.34 s.

This 4.1's **second PSRAM chip is faulty**. The delay fits on the first chip (a
`static_assert` keeps it below 8 MB) and is tested at power-on: if the test fails, the short
delay in RAM2 is used instead.
