# avr: a microcontroller that plays

[![Listen: AVR, a chip's organ, its acid box, its drums, its strings](../../manual/sounds/acid-avr.avif)](../../manual/sounds/acid-avr.webm)

An ATmega328P (Arduino Uno, Nano) in software: it runs a `.hex` and its pins are the sound.
[AvrCore.cpp](../../../brain/src/ACID/AVR/AvrCore.cpp) is the chip and knows nothing of music,
[Avr.cpp](../../../brain/src/ACID/AVR/Avr.cpp) puts the keys, the knobs, a filter and the sequencer round it,
[Shelf.hpp](../../../brain/src/ACID/AVR/Shelf.hpp) watches the folder of the user's programs,
[AvrPanel.cpp](../../../brain/src/ACID/AVR/AvrPanel.cpp) draws it, [main.cpp](../../../brain/src/ACID/AVR/main.cpp) is the process. It is one of
the [instrument cells](../cells.md#instruments-abi-10): up to four, `avr.1.*` to `avr.4.*`, each with a mixer track (AVR, AVR 2...)
and a MIDI OUT destination. What its panel does is in the [manual](../../manual/acid.md#avr).

![The AVR](../../manual/images/acid-avr.png)

## The chip

All instructions of the ATmega328P with their cycles, and:

| Part | As far as it goes |
|---|---|
| timers 0, 1, 2 | every mode, both outputs, overflow and compare interrupts. No input capture, no external clock |
| ports | with pull-ups, INT0, INT1, pin changes |
| ADC | all channels, single and free running, its interrupt, the time it takes |
| USART | both ways. What it says is on the panel, MIDI goes in at any baud rate the program sets |
| SPI, as master | an MCP4901 to MCP4922 converter listens; its chip select may be any pin |
| TWI, as master | an MCP4725 converter listens at 0x60 to 0x67 |
| EEPROM, watchdog, sleep | yes; the EEPROM is empty after the cell starts |

Not there: the analog comparator, a program that writes its own flash, a bootloader, SPI and TWI as slave, and converters driven by bit-banging.
It starts at address 0, so the `.hex` without the bootloader is the right one.

## From a pin to sound

A pin is a list of moments at which it goes up or down, in cycles of the crystal: 62.5 ns at 16 MHz. Each step is drawn into the output as
a band-limited one (64 phases, 24 points), so a PWM of 62 kHz at a rate of 48 kHz leaves only its average, and no aliases.
Everything takes that path:

| JACK | What is added up |
|---|---|
| one pin | its level |
| D9+D10 | two PWM pins, the second 1/128 as loud: 14 bits from two times seven |
| D9 / D10, D3 / D11 | left and right |
| the ladder | D0 to D7, each half as loud as the next: an R-2R converter |
| SPI, I2C | the converter's voltage, each time a value is taken |
| AUTO | looks which of these the program uses, fifty times a second. A converter goes before a PWM pin, that before the ladder, that before a pin switched by hand. It never goes down that list until a reset: a program that falls silent may still switch a lamp or a select line |

After that an RC low-pass, a high-pass at a few Hz, drive, the filter and the VCA.

## Programs

Eleven of our own are in [programs/](../../../brain/src/ACID/AVR/programs/), in C, with the `.hex` beside each, which the cell carries
in itself. They run on a real board too: a PWM pin, a resistor and a capacitor. `build.sh` there makes the `.hex` again, with avr-gcc in a
container; only who changes a program needs it. [board.h](../../../brain/src/ACID/AVR/programs/board.h) has what they share.
Names, and what the knobs are called, are in `Avr::firmwares()`.

The user's are in `~/twonk/avr` (`TWONK_AVR` is another place), the `AVR` of the [share](../share.md): `.hex`, or `.bin` as a plain image. A file
keeps its number in `numbers.txt` there, by which a session knows it. The thread that reads them is not the one that plays.

## Cost

13 to 24 % of one of the Pi 4's cores, by the program, and no block over 38 % of its time (128 frames at 48 kHz, the synth by itself). It is the
most expensive of the ACID page's. A faster crystal costs more, a program that sleeps costs less. simavr, a well-known simulator, takes 56 %
there for the same program.

## Tests

`make test_avr` in `brain/test`: 2.3 million random instructions against a sum that was found equal to simavr's, all timer modes against the data
sheet's periods, interrupts, ADC, serial port, converters, every program heard and in tune, the folder, garbage in every control, the
presets' levels. `make run-test_synth_cell`: the cell against the same class, sample for sample. For pictures: `TWONK_ACID_AVR=1` with
`TWONK_AVR_PRESET=n`, `TWONK_AVR_SEQ=1`, `TWONK_AVR_LIST=1`.
