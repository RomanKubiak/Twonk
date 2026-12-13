# XIAO MIDI Synthesizer on the core

The Seeed XIAO MIDI Synthesizer is a SAM2695 GM synth (64 voices, GS effects) driven by a XIAO
ESP32-C3. The C3's USB is a fixed serial/JTAG unit with no USB MIDI, so the core reaches it in two
steps:

- `firmware/`: the C3 passes whatever arrives on its USB serial port, unchanged, to the
  SAM2695's MIDI IN (XIAO D6, 31250 baud). Button A is a panic button (all notes off).
- `bridge/`: `xiao-midi-bridge` on the Pi is an ALSA sequencer port named **XIAO Synth** whose
  MIDI goes to `/dev/serial/by-id/usb-Espressif_*`. It (re)opens the serial port whenever the
  synth appears. Pick **XIAO Synth** as a MIDI OUT in the core.

The CTRLR panel is `ctrlr6/xiao-synth/`: the PANEL page has everything (the big display), and
PART / TONE / FX / EQ / MASTER / MIC IN split it up for the 5" one.

```sh
./build.sh firmware                 # build (PlatformIO)
./build.sh flash-on atom@CORE       # flash; the factory image is saved first, the first time
./build.sh restore-on atom@CORE     # put the factory firmware back
./build.sh bridge-on atom@CORE      # install the bridge service
```

The board, from Seeed's schematic: XIAO D0-D3 are the four buttons (pulled up), D6 is
SYS_MIDI (to the chip, the blue LED and the Grove socket - do not feed MIDI into the Grove
socket, it would fight D6), D4/D5 and D7-D10 are free on the headers. The SAM2695 drives the
3.5 mm jack directly and a PAM8403 for the speaker; its MICIN (pin 7) is left unconnected.
