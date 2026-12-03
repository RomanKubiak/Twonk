# prophet/: a Sequential Prophet VS module (RP2350)

Firmware for a **Pimoroni Pico Plus 2** (RP2350B, 16 MB flash) with a **PCM5102** I2S DAC. It
plays a Prophet VS:
- eight voices, each with four wavetable oscillators blended in the vector plane;
- 5-point envelopes, a CEM3379-style low-pass filter, and chorus;
- split and double layers, and the arpeggiator.

The core plays it over USB-MIDI and edits it from its Ctrlr panel. Its line output goes into the
8x8 mixer like the other modules.

The synthesis is not written here. It's **PicoFaceVS** from Michi71's
[PicoVintageSynthCollection](https://github.com/Michi71/PicoVintageSynthCollection), a native
engine written from the VS's OS r1.2 firmware, its service manual and the CEM3379 data sheet. It
lives in the `upstream/` submodule (pinned to 26260b2) and is compiled unchanged: the engine,
the parameter table, the dumps and the flash store. This directory adds:
- a firmware around it with no panel (`src/`);
- a MIDI controller carried over from upstream's `VS_Controller` (`src/Controller.cpp`);
- groovecan's settings block, which replaces the panel.

Licence: upstream is GPL-3.0-or-later, and so is what is derived from it here.

**Status:**
- **Done:** it builds (222 KB flash, 140 KB RAM, no warnings), and the host tests pass. They
  cover the MIDI parser; notes, chords and release; settings, parameters, Write and recall;
  dump round trips; receive modes; and the flash store surviving a restart.
- **Not done yet:** it has not run on the board. No sound, load or flash-timing figures have
  been measured here. Upstream measured 67 % peak load at eight voices at 44.1 kHz and 444 MHz.

## Hardware

| PCM5102 module | Pico Plus 2 |
|---|---|
| VIN | 3V3 (pin 36) or VSYS (pin 39) |
| GND | GND |
| BCK | GP27 (pin 32) |
| DIN | GP26 (pin 31) |
| LCK | GP28 (pin 34) |
| SCK | GND (the DAC takes its clock from BCK) |
| FMT, FLT, DEMP | low |
| XSMT | high |

These are the pins upstream's own board uses, so its wiring notes apply. Other details:
- USB-C goes to the core.
- UART0 (GP0 TX, GP1 RX, 115200) prints the clock and flash setup at boot, and the load every
  5 s.
- The LED flashes once a second while the audio runs, and stays lit briefly after each note.

**Clock:** like upstream, it runs at **444 MHz with the core at 1.60 V**. Upstream's note says
1.60 V was never bisected downward. The flash read timing is measured at boot, not assumed: a
checksum of the image at the bootrom's timing, then the fastest of 148, 111 and 55 MHz that
reproduces it. The Pico Plus 2 feeds the core from the RP2350's own regulator, which the
overclock needs.

## Build and flash

On the build host:

```
./build.sh            # -> build/prophet.uf2 (podman, odyssey's SDK image plus numpy)
./build.sh test       # host tests
./flash.sh            # a board on this machine (BOOTSEL the first time)
./flash.sh atom@groovecan   # a board plugged into the core
```

- Files of your own in [roms/](roms/README.md) make the waves and tables exact and add the Pro VS
  Mini's waves 0-31, ADSR times and chord sets, plus your `.syx` banks. Without them the build
  uses upstream's harmonic table and an init program.
- USB: `0xCAFE:0x4006` (odyssey is `:4005`), product "prophet VS", ALSA port "prophet VS MIDI".

## MIDI

As upstream's [PicoFaceVS README](upstream/instruments/PicoFaceVS/README.md) describes, apart from
the panel:

- **Notes, wheels, pressure, pitch bend** (±2 semitones).
- **CC 1/4** mod wheel. **CC 2** pressure. **CC 7** volume. **CC 16/17** joystick (64 =
  centre). **CC 64/69** alternate release. **CC 66** hold. **CC 120/123** all notes off.
- **Programs:** CC 32 picks the bank (0 = VS programs, 1 = Pro VS Mini patches), then a program
  change.
- **MIDI clock** steps the arpeggiator when its clock is set to MIDI.
- **Receive modes 1, 3 and 4.** Mode 3 can use two channels for a split or double program.
- **VS parameters over NRPN** (owner's manual table 14-1): 99/98 select, 38 then 6 for the data,
  as the slider position.
  - Received by default: the core is the panel. On the VS this starts off.
  - With "transmit" on, a program change also sends its edit buffer, so a panel follows.
- **SysEx:**
  - one VS program `F0 01 0A nn`, a bank `F0 01 0A 64`, or the user waves `F0 01 0A 7F`;
  - dump requests `F0 01 00 nn F7`;
  - sample dump standard for single waves;
  - Pro VS Mini patch banks `F0 00 20 32`.
- **Edit-buffer request** (groovecan): `F0 01 00 7E F7`. The edit buffer comes back as a program
  dump numbered with the selected program.

### Settings block: NRPN 99 = 16, 98 = n, then CC 6 = value

This replaces upstream's panel. The values are used as sent, 0-127; signed ones are centred
on 64.

| n | Setting | Values |
|---|---|---|
| 0 | volume | 0-100 (80 = the engine's own level) |
| 1 | effect | 0 as programmed, 1 off, 2 chorus, 3 ensemble, 4 VS chorus |
| 2 | arpeggiator | 0 off, 1 on, 2 latch |
| 3 | clocks per step | 1-24 |
| 4 | arpeggiator clock | 0 internal, 1 MIDI |
| 5 | chord set | 0 off, 1-8 (needs the Pro VS Mini data) |
| 6 | receive mode | 0 = mode 1 (omni), 1 = mode 3 (poly), 2 = mode 4 (mono) |
| 7 | right (base) channel | 0-15 |
| 8 | left channel | 0-15 (the linked program of a split or double, mode 3) |
| 9 | arpeggiator out channel | 0 off, 1-16 |
| 10 | parameters over MIDI | bit 0 receive, bit 1 transmit |
| 11 | overflow | 0/1 (notes past eight go out on the right channel) |
| 12, 13 | joystick X, Y | 64 = centre |
| 14 | arpeggiator transpose | 64 = none |
| 20 | **Write** | store the edit buffer as program 0-99 |
| 21 | Compare | 1 = play the stored program |
| 23 | Factory reset | 127 |
| 24 | send the edit buffer | any value |

Settings (1-13) and the selected program are kept in flash.

## The core's panel

[`ctrlr6/prophet-vs/prophet-vs.json`](../ctrlr6/prophet-vs/prophet-vs.json) is the Ctrlr panel for
this module. `./build.sh panel` writes it with `tools/vs_ctrlr.cpp`, from upstream's parameter
table, so don't edit the JSON.
- **Pages:** OSC / FILTER, ENVELOPES, LFO, MOD, ARP / PAN, and SETUP for the settings block.
  SETUP also has WRITE (into SLOT), COMPARE, GET, SEND and a two-step factory RESET.
- **Parameters:** every VS parameter apart from the name, sent as table 14-1 NRPNs. The panel's
  value is the parameter's own: the tool works out the slider position that gives it, and
  checks every value of every parameter against `paramSetSlider`.
- **Following the module:**
  - When it loads, the panel turns on "transmit" (NRPN 16:10 = 3) and asks for the edit buffer.
  - The module then sends its edit buffer at each program change, and the panel reads the
    dump into every parameter and shows the program's name.
- **Port:** `"port": "prophet"`. A new instance finds the module among the MIDI devices
  enabled in CONFIG > MIDI by its port name, and uses it as both MIDI OUT and MIDI IN.

The tool also writes `core/test/prophet-vs-dump.txt`. `test_ctrlr` uses it to check every NRPN
the panel builds and the dump reader against upstream's own code.

## Memory

- **Settings:** the top flash sector.
- **The VS memory:** 100 programs and 32 user waves, plus the cartridge copy. It sits where
  upstream's store puts it (`shim/veeprom.h` keeps the offset), so a board that ran PicoFaceVS
  keeps its programs.
- **When it's written:** 1.5 s after the last change, and only when nothing sounds. The audio is
  held at silence during the write instead of playing whatever DMA reads.

## Layout

| | |
|---|---|
| `src/Main.cpp` | one loop on core 0: USB, MIDI into the controller, housekeeping, rendering into free audio blocks (upstream runs everything on one core too) |
| `src/Controller.cpp` | upstream's MIDI behaviour without the panel, plus the settings block |
| `src/Audio.cpp` | odyssey's PIO I2S, with a 4-block ring that the main loop fills |
| `src/Clock.cpp` | voltage, 444 MHz, flash timing check, post-write restore |
| `src/Flash.cpp` | the settings sector |
| `src/MidiParser.cpp`, `src/UsbMidi.cpp` | the MIDI stream; the output ring behind upstream's `vs_sysex_write` |
| `tools/vs_ctrlr.cpp` | writes the core's Ctrlr panel and its test vector |
| `shim/` | the three headers upstream's `vs_store.cpp` expects from its own core |
| `upstream/` | the submodule; `tools/vs_data` generates the wave and table headers at configure time |
