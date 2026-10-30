# teensy/ — groovecan sound engine (Teensy 4.0 + Audio Shield)

The Teensy 4.0 with a PJRC Audio Shield (Rev D, SGTL5000 codec) is groovecan's
sample/voice engine, replacing the Robertsonics Tsunami. The core (Pi 3B+)
sequencer triggers voices over USB (MIDI + serial); the Teensy renders them
through the Audio Shield and reads WAV kits from the shield's microSD slot.

Built with PlatformIO on the **Arduino** framework (`board = teensy40`).

```sh
pio run -d teensy            # build
pio run -d teensy -t upload  # flash (Teensy in program mode)
pio device monitor           # USB serial debug (115200)
```

- Config: [platformio.ini](platformio.ini) — `env:teensy40`, `framework = arduino`,
  `-D USB_MIDI_SERIAL`. The Teensy Audio and SD libraries ship with the teensy
  platform; only extra libraries go in `lib_deps`.
- [src/main.cpp](src/main.cpp) — firmware entry points (`setup`/`loop`).
- [src/audio.cpp](src/audio.cpp) — Teensy Audio graph sketch (edit in the
  [Audio System Design Tool](https://www.pjrc.com/teensy/gui/)).

## Samples

Drum kits live as `.zip` archives in [../samples/](../samples/). Lay the WAVs
out on the Audio Shield microSD card for the Teensy SD player (kit-to-slot
layout is defined in firmware).
