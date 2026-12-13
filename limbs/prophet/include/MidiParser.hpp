/// @file
/// @brief MIDI byte stream to messages: running status, realtime bytes anywhere, and SysEx
/// collected whole (up to `sysExMax` bytes, F0 to F7 inclusive). No USB here, so the host
/// tests drive it directly.
#pragma once

#include <cstddef>
#include <cstdint>

#include "Config.hpp"

namespace prophet {

/// @brief What the parser hands on. Channels are 0..15.
class MidiSink {
public:
    virtual ~MidiSink() = default;
    virtual void noteOn(std::uint8_t channel, std::uint8_t note, std::uint8_t velocity) = 0;
    virtual void noteOff(std::uint8_t channel, std::uint8_t note) = 0;
    virtual void controlChange(std::uint8_t channel, std::uint8_t cc, std::uint8_t value) = 0;
    virtual void programChange(std::uint8_t channel, std::uint8_t program) = 0;
    virtual void pressure(std::uint8_t channel, std::uint8_t value) = 0;
    /// @param bend -8192..+8191
    /// @param channel 0-15.
    virtual void pitchBend(std::uint8_t channel, std::int16_t bend) = 0;
    /// @param status F8 clock, FA start, FB continue, FC stop ...
    virtual void realtime(std::uint8_t status) = 0;
    /// @brief One complete message, F0 ... F7.
    virtual void sysEx(const std::uint8_t* data, std::size_t length) = 0;
};

/// @brief Byte-at-a-time MIDI parser.
class MidiParser {
public:
    explicit MidiParser(MidiSink& sink) : sink(sink) {}

    void feed(std::uint8_t byte);
    void feed(const std::uint8_t* data, std::size_t length) {
        for (std::size_t i = 0; i < length; ++i) feed(data[i]);
    }
    /// SysEx messages dropped for being longer than @ref sysExMax.
    std::uint32_t droppedSysEx() const { return dropped; }

private:
    void dispatch();

    MidiSink& sink;
    std::uint8_t status = 0;        ///< running status, 0 = none
    std::uint8_t data[2]{};
    int count = 0;                  ///< data bytes so far
    bool inSysEx = false;
    bool sysExOverflow = false;
    std::size_t sysExLength = 0;
    std::uint32_t dropped = 0;
    std::uint8_t sysExBuffer[sysExMax];
};

}  // namespace prophet
