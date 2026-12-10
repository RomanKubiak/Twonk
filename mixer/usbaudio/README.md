# Multichannel USB audio for the Teensy 4 core

The core files from [alex6679/teensy-4-usbAudio](https://github.com/alex6679/teensy-4-usbAudio)
(MIT, see LICENSE; the commit is in UPSTREAM): USB Audio Class 2 with up to 16 channels each
way, 16 or 24 bit, the Teensy's audio clock the master and the host following it through the
feedback endpoint. They are written for Teensyduino 1.59, so the mixer builds on the Teensy
platform 5.0.0 (platformio.ini).

`tools/uac2_core.py` lays them over a copy of the framework's `cores/teensy4` in the build
directory and compiles the core from that copy; the installed framework is not changed.

Changed here: `usb_desc.h` gives more than 8 channels a channel layout (none: 0), at both speeds.
