// groovecan sound engine — Teensy 4.0 + Audio Shield (SGTL5000).
//
// Replaces the Tsunami: the core sequencer triggers voices over USB (MIDI +
// serial) and this firmware renders them through the Audio Shield, reading WAV
// kits from the microSD card. The audio graph is sketched in audio.cpp.
//
// Trigger handling and SD playback are not implemented yet; setup()/loop() are
// the PlatformIO entry points to build that on.
#include <Arduino.h>
#include <SDShell.h>

void setup() {}
void loop() {}
