# prophet/: a Sequential Prophet VS module (RP2350)

Firmware for a **Waveshare RP2350-Touch-LCD-2.8** (RP2350A, 16 MB flash, its own PCM5101A DAC
and a 2.8" touch screen), the board the mangler used to run on. It still builds for the first
board, a **Pimoroni Pico Plus 2** with a **PCM5102** module (`PROPHET_BOARD`, below). It plays a
Prophet VS:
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
- a MIDI controller carried over from upstream's `VS_Controller` (`../../limbs/prophet/src/Controller.cpp`);
- twonk's settings block, which replaces the panel;
- on the Waveshare board, a touch panel on core 1 (`../../limbs/prophet/src/Panel.cpp`, see [Touch panel](#touch-panel)).

Licence: upstream is GPL-3.0-or-later, and so is what is derived from it here.

**Status:**
- **Done:** it builds (222 KB flash, 140 KB RAM, no warnings), and the host tests pass. They
  cover the MIDI parser; notes, chords and release; settings, parameters, Write and recall;
  dump round trips; receive modes; and the flash store surviving a restart.
- **2026-12-06, Waveshare board:** flashed over the core. It boots at 444 MHz, enumerates as
  `prophet VS`, and takes notes and NRPNs without falling over.
- **Data:** built from the VS OS r1.2 EPROMs in `roms/` (exact waves and tables). Without
  them the waves come from the Evolver's dump, and only then from upstream's harmonic
  table. Waves 0-31 and the 100 programs are the VS factory set, from a wave dump and a bank
  in `roms/` (see its README). The Pro VS Mini's firmware here is encrypted, so its ADSR
  times and its patch banks stay unused.
- **Not checked yet:** the screen, the touch, and the sound, by eye and ear. No load or
  flash-timing figures have been read off UART0 yet. Upstream measured 67 % peak load at eight
  voices at 44.1 kHz and 444 MHz. The panel runs from flash on core 1, so it shares the XIP
  cache with the engine; the load in the panel's top right corner shows what that costs.

## Hardware

### Waveshare RP2350-Touch-LCD-2.8 (default)

Nothing to wire.

| What | Pins |
|---|---|
| PCM5101A I2S | BCK GP2, LRCK GP3, DIN GP4. The DAC feeds the APA2068 amp on J6 (a speaker level, bridged). For the mixer's line input take the DAC's output before the amp, or the amp's output through a divider. |
| ST7789T3 320x240 | SPI1: SCK GP10, MOSI GP11, CS GP13, DC GP14, RST GP15, backlight GP16. 55.5 MHz (clk_peri 444 MHz / 8). |
| CST328 touch | I2C1: SDA GP6, SCL GP7, RST GP17, INT GP18 |
| Power | BAT_EN GP26 is driven high, so it stays on when running from a battery |
| UART0 | GP0 TX, GP1 RX (J4/J5) |

There is no user LED (GP25 is the battery key's input). The drivers for the screen and the touch
come from the mangler's `rp2350lcd` branch (`../../limbs/prophet/src/lcd/`).

### Pimoroni Pico Plus 2 (`-DPROPHET_BOARD=pico_plus2`)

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
- The LED (Pico Plus 2 only) flashes once a second while the audio runs, and stays lit briefly
  after each note.

**Clock:** like upstream, it runs at **444 MHz with the core at 1.60 V**. Upstream's note says
1.60 V was never bisected downward. The flash read timing is measured at boot, not assumed: a
checksum of the image at the bootrom's timing, then the fastest of 148, 111 and 55 MHz that
reproduces it. The Pico Plus 2 feeds the core from the RP2350's own regulator, which the
overclock needs. So does the Waveshare board's RP2350A.

## Build and flash

On the build host:

```
./build.sh            # -> build/prophet.uf2 for the Waveshare board (podman, odyssey's SDK image plus numpy)
PROPHET_BOARD=pico_plus2 ./build.sh   # the Pico Plus 2 + PCM5102 instead
./build.sh test       # host tests
./flash.sh            # a board on this machine (BOOTSEL the first time)
./flash.sh atom@twonk   # a board plugged into the core
```

- Files of your own in [roms/](prophet/roms.md) make the waves and tables exact and add the Pro VS
  Mini's waves 0-31, ADSR times and chord sets, plus your `.syx` banks. Without them the build
  uses upstream's harmonic table and an init program.
- USB: `0xCAFE:0x4006` (odyssey is `:4005`), manufacturer "twonk", product "prophet VS", ALSA port "prophet VS MIDI".

## MIDI

As upstream's PicoFaceVS README (`limbs/prophet/upstream/instruments/PicoFaceVS.md`) describes, apart from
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
- **Edit-buffer request** (twonk): `F0 01 00 7E F7`. The edit buffer comes back as a program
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

## Touch panel

Waveshare board only. The panel runs on core 1, and core 0 keeps the engine and the controller
to itself. The panel only sends MIDI, and core 0 plays it through a parser of its own:
- parameters as table 14-1 NRPNs;
- the joystick as NRPN 16:12/13;
- programs as bank select and program change.

So whatever the panel does, the core's Ctrlr panel could have done too, and the two follow
each other. Core 0 publishes the edit buffer, the program, the joystick and the load 20 times
a second. Only the screen bands that changed are sent to the LCD. During a flash write core 1
is held in RAM (`multicore_lockout`).

**Top bar:** `<` `>` step the program, then its number and name (`*` once edited), then
VS / MINI to switch the bank. The eight voice bars and the load are at the right, above
USB (green once the core has the device configured).

**Pages** (the tabs at the bottom):

| Page | What it shows | Touch |
|---|---|---|
| **JOY** | The X-Y joystick: the A/B/C/D diamond with each corner's wave drawn, the stick, and the recorded path. | Drag in the pad to move the stick. |
| | The recorder: **REC** arms it. In **FREE** mode recording starts when the finger touches the pad, records 20 ms a point for up to 10.24 s, and stops at REC again. In **MIDI SYNC** mode it starts on the next bar of the core's MIDI clock (FA zeroes the count), records one point per clock for 1, 2 or 4 bars (**LEN**), then stops by itself. | **PLAY/STOP** loops the recording, locked to the clock in sync mode. A finger on the pad overrides playback. **CENTRE** stops and centres the stick. The tempo is shown. |
| **OSC** | The four oscillators, each wave drawn from the engine's own samples, with wave, coarse and fine. | Drag the picture or the boxes. |
| **ENV** | FILTER / AMP / MIX. The filter and amp envelopes are drawn: L0 to L3 linear, hold until key up, then an exponential release to L4. The width of each segment grows with its rate. The mix envelope is drawn as its path over the A/B/C/D plane. The loop and repeat are shown. | Drag a point up or down to set its level; on MIX, drag the points anywhere. The boxes hold the rates, levels, loop and repeat. |
| **FILT** | The response of the four-pole filter with feedback (`1/((1+s)^4+k)`) on a 20 Hz-20 kHz, +24/-48 dB grid. The cutoff comes from upstream's CEM3379 constants. A dashed curve shows roughly where the envelope amount takes it. | Cutoff, resonance, envelope amount; keyboard amount; keyboard / velocity / LFO 1 / LFO 2 / pressure to the filter. |
| **LFO** | Both LFOs: shape drawn, rate, amount, and the ten destination switches. | Tap a switch or the shape. |

Boxes: drag up or down to change the value; a fast stroke goes further. Tap an enum to step
it, or a switch to flip it. A box being dragged turns blue. A switch that's on is green.

## The core's panel

[`ctrlr6/prophet-vs/prophet-vs.json`](../../brain/ctrlr6/prophet-vs/prophet-vs.json) is the Ctrlr panel for
this module. `./build.sh panel` writes it with `../../limbs/prophet/tools/vs_ctrlr.cpp`, from upstream's parameter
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

The tool also writes `brain/test/prophet-vs-dump.txt`. `test_ctrlr` uses it to check every NRPN
the panel builds and the dump reader against upstream's own code.

## Memory

- **Settings:** the top flash sector.
- **The VS memory:** 100 programs and 32 user waves, plus the cartridge copy. It sits where
  upstream's store puts it (`../../limbs/prophet/shim/veeprom.h` keeps the offset), so a board that ran PicoFaceVS
  keeps its programs.
- **When it's written:** 1.5 s after the last change, and only when nothing sounds. The audio is
  held at silence during the write instead of playing whatever DMA reads.

## Layout

| | |
|---|---|
| `../../limbs/prophet/src/Main.cpp` | one loop on core 0: USB, MIDI into the controller (core's and panel's), housekeeping, rendering into free audio blocks, the panel's state (upstream runs everything on one core too) |
| `../../limbs/prophet/src/Controller.cpp` | upstream's MIDI behaviour without the panel, plus the settings block |
| `../../limbs/prophet/src/Audio.cpp` | odyssey's PIO I2S, with a 4-block ring that the main loop fills |
| `../../limbs/prophet/src/Panel.cpp` | the touch panel on core 1 (Waveshare board) |
| `../../limbs/prophet/src/lcd/` | ST7789 / CST328 / 5x7 font drivers, from the mangler's `rp2350lcd` |
| `boards/` | the Waveshare board header (from the mangler) |
| `../../limbs/prophet/src/Clock.cpp` | voltage, 444 MHz, flash timing check, post-write restore |
| `../../limbs/prophet/src/Flash.cpp` | the settings sector |
| `../../limbs/prophet/src/MidiParser.cpp`, `../../limbs/prophet/src/UsbMidi.cpp` | the MIDI stream; the output ring behind upstream's `vs_sysex_write` |
| `../../limbs/prophet/tools/vs_ctrlr.cpp` | writes the core's Ctrlr panel and its test vector |
| `shim/` | the three headers upstream's `vs_store.cpp` expects from its own core |
| `upstream/` | the submodule; `tools/vs_data` generates the wave and table headers at configure time |
