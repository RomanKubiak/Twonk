# Multichannel USB audio for the Teensy 4 core

The core files from [alex6679/teensy-4-usbAudio](https://github.com/alex6679/teensy-4-usbAudio)
(MIT, see LICENSE; the commit is in UPSTREAM): USB Audio Class 2 with up to 16 channels each
way, 16 or 24 bit, the Teensy's audio clock the master and the host following it through the
feedback endpoint. They are written for Teensyduino 1.59, so the mixer builds on the Teensy
platform 5.0.0 (platformio.ini).

`tools/uac2_core.py` lays them over a copy of the framework's `cores/teensy4` in the build
directory and compiles the core from that copy; the installed framework is not changed.

Changed here: `usb_desc.h` gives more than 8 channels a channel layout (none: 0), at both speeds.

Also changed, both to keep the audio running next to other USB devices:

- `usb_desc.h`: the audio input (to the host) is on endpoint 7, not 5. The i.MX RT1062 has a
  chip erratum, ERR050101: while an isochronous IN endpoint is enabled, an IN packet the host
  addresses to *another* device on the bus with the same endpoint number silently unprimes this
  device's other endpoints. The Tascam's playback feedback is on IN 5, and next to it 2-6% of
  the requests to the mixer timed out and the device hung. Endpoint numbers of isochronous IN
  endpoints (6, the feedback, and 7) must differ from those of every other device on the bus -
  a second mixer included (newer silicon, maskset 1N00X, has it fixed).
- `usb_midi.c`, `usb_serial.c` (the framework's, 1.59): their short critical sections turned the
  USB interrupt off in the NVIC. `usbMIDI.read()` does that on every pass of the loop, and when
  the audio interrupt landed inside, USB stayed off for the whole 1.4 ms of mixing: about 2% of
  the packets to the host went out empty, and the recording ran that much slow. They turn all
  interrupts off instead, for the few instructions they take.
- `usb_desc.h`, the polling interval: 16 channels go in packets every 250 us (384 bytes), not
  500 us (768). The Pi 4's USB controller cannot place the long ones next to the Tascam and the
  video grabber (1024 bytes in every 125 us slot): packets were skipped (status -18), and a
  capture started during playback got nothing. 125 us packets do not work either: the Tascam's
  feedback is skipped then.
- `usb.c`, SET_CONFIGURATION: the endpoints are flushed before they are set up. The host setting
  the device up again without a bus reset (a driver rebound, the device turned off and on in
  Linux) cleared the transfer lists under the hardware, and the mixer hung until unplugged.
