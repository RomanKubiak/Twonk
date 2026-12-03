/// @file
/// @brief USB-MIDI glue: bytes from TinyUSB into the parser, and an output ring that upstream's
/// dump code (vs_sysex_room / vs_sysex_write) and the controller's channel messages write to.
#pragma once

#include <cstddef>
#include <cstdint>

#include "MidiParser.hpp"

namespace prophet::usbmidi {

/// @brief Read what the host sent and hand it to @p parser; send what is queued. Main loop.
void task(MidiParser& parser);

/// Bytes the output ring still takes.
std::size_t room();
/// Queue bytes for the host (dropped if they do not fit: callers check @ref room).
void write(const std::uint8_t* data, std::size_t length);

}  // namespace prophet::usbmidi
