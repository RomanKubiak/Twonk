// SPDX-License-Identifier: GPL-3.0-or-later
/// @file
/// @brief The touch panel on the Waveshare RP2350-Touch-LCD-2.8, run on core 1.
///
/// Core 0 keeps the engine and the controller to itself, as upstream does. The panel never
/// touches them. Core 0 publishes a @ref State twenty times a second, and the panel turns what
/// is touched into MIDI messages. Core 0 takes those (@ref takeMidi) and plays them through a
/// parser of their own, the same way the core's MIDI arrives:
/// - the VS parameters: NRPN, table 14-1, as the Ctrlr panel sends them;
/// - the joystick: groovecan's NRPN 16:12/13;
/// - programs: bank select and program change.
///
/// Five pages: JOY (the X-Y joystick with a recorder, free running or synced to MIDI clock),
/// OSC (the four waves drawn), ENV (the three envelopes, drawn and draggable), FILT (the
/// response) and LFO (both LFOs and their destinations).
#pragma once

#include <cstdint>

namespace prophet::panel {

inline constexpr int fieldCount = 116;      ///< provs::Engine::kVsFields

struct State {
    std::uint8_t bank = 0, program = 0;     ///< as Controller::settings()
    std::uint16_t count = 0;                ///< programs in the bank playing
    char name[20] = "";
    bool edited = false;
    std::uint8_t fields[fieldCount]{};      ///< the edit buffer
    std::uint8_t voices = 0;                ///< sounding now, of 8
    std::uint8_t load = 0, peak = 0;        ///< percent
    std::uint32_t underruns = 0;
    std::int8_t joyX = 0, joyY = 0;         ///< -64..+64
    std::uint8_t channel = 0;               ///< the right (base) channel the panel plays on
    bool usb = false;                       ///< the core has the USB device configured
};

/// MIDI clock as it arrives (core 0 writes, the panel reads): F8 counts, FA zeroes the count
/// and starts, FB starts, FC stops.
extern volatile std::uint32_t midiClock;
extern volatile bool midiRunning;

/// Core 0: start core 1 with the panel; returns once it runs. Call before any flash write.
void start();
/// Core 0: around a flash write, core 1 is held in RAM (it runs from flash otherwise).
void pause();
void resume();
/// Core 0: hand over the latest state.
void publish(const State& s);
/// Core 0: the next message the panel sent, 1-3 bytes; false when there is none.
bool takeMidi(std::uint8_t msg[3], int& length);

}  // namespace prophet::panel
