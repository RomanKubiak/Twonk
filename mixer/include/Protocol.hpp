/// @file
/// @brief The mixer's SysEx, over its USB MIDI port. Shared by the firmware and the core.
///
///     F0 7D 67 6D <command> ... F7          (7D: the non-commercial ID; 67 6D: "gm")
///
/// | command | way | after it | |
/// |---|---|---|---|
/// | 01 set | both | target, index, value hi 7, value lo 7 | a parameter (MixerSpec.hpp); the mixer echoes it |
/// | 02 meters | mixer to core | 32 strip, 32 output, 32 gain reduction, 7 bits each | about 30 a second, for 5 s after any message from the core |
/// | 03 dump | core to mixer | | every parameter back as sets, then a status |
/// | 04 status | mixer to core | version, boards, kHz, CPU %, PSRAM MB, stored | |
/// | 05 store | core to mixer | | keep the settings (EEPROM); they come back at power-on |
/// | 06 hello | core to mixer | | a status back |
///
/// Meter bytes: peaks in dB from -60 (0) to +6 (127); gain reduction in quarter dB (0 - 127).
#pragma once

#include "MixerSpec.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace gmix::proto {

inline constexpr std::uint8_t id[3] = {0x7D, 0x67, 0x6D};
enum Command : std::uint8_t { set = 1, meters = 2, dump = 3, status = 4, store = 5, hello = 6 };
inline constexpr std::uint8_t version = 2;   ///< 2: 32 strips and outputs (the USB channels)
inline constexpr std::size_t metersLength = 5 + stripCount + outputCount + stripCount + 1;

struct Message {
    Command command{};
    std::uint8_t target = 0, index = 0;
    int raw = 0;
    const std::uint8_t* body = nullptr;   ///< what follows the command
    std::size_t bodyLength = 0;
};

/// @brief One SysEx message (with or without its F0 / F7) read. @return false: not the mixer's.
inline bool parse(const std::uint8_t* msg, std::size_t len, Message& m)
{
    if (len && msg[0] == 0xF0) { ++msg; --len; }
    if (len && msg[len - 1] == 0xF7) --len;
    if (len < 4 || msg[0] != id[0] || msg[1] != id[1] || msg[2] != id[2]) return false;
    m.command = static_cast<Command>(msg[3]);
    m.body = msg + 4;
    m.bodyLength = len - 4;
    if (m.command == set) {
        if (m.bodyLength < 4) return false;
        m.target = m.body[0];
        m.index = m.body[1];
        m.raw = (m.body[2] & 0x7F) << 7 | (m.body[3] & 0x7F);
    }
    return true;
}

inline std::size_t head(std::uint8_t* out, Command c)
{
    out[0] = 0xF0; out[1] = id[0]; out[2] = id[1]; out[3] = id[2]; out[4] = c;
    return 5;
}

/// @return the bytes written (10).
inline std::size_t buildSet(std::uint8_t* out, std::uint8_t target, std::uint8_t index, int raw)
{
    std::size_t n = head(out, set);
    raw = raw < 0 ? 0 : (raw > rawMax ? rawMax : raw);
    out[n++] = target & 0x7F; out[n++] = index & 0x7F;
    out[n++] = static_cast<std::uint8_t>(raw >> 7); out[n++] = static_cast<std::uint8_t>(raw & 0x7F);
    out[n++] = 0xF7;
    return n;
}

/// @return the bytes written (5 + 1).
inline std::size_t buildCommand(std::uint8_t* out, Command c)
{
    std::size_t n = head(out, c);
    out[n++] = 0xF7;
    return n;
}

inline std::uint8_t peakByte(float peak)
{
    const float db = 20.0f * std::log10(peak + 1e-9f);
    const float t = (db + 60.0f) / 66.0f * 127.0f;
    return static_cast<std::uint8_t>(t < 0.0f ? 0 : (t > 127.0f ? 127 : t));
}
inline float peakDb(std::uint8_t b) { return b == 0 ? -120.0f : static_cast<float>(b) / 127.0f * 66.0f - 60.0f; }
inline std::uint8_t reductionByte(float db) { const float q = -db * 4.0f; return static_cast<std::uint8_t>(q < 0 ? 0 : (q > 127 ? 127 : q)); }

/// @return the bytes written (@ref metersLength).
inline std::size_t buildMeters(std::uint8_t* out, const float* inPeaks, const float* outPeaks, const float* reductionDb)
{
    std::size_t n = head(out, meters);
    for (int i = 0; i < stripCount; ++i) out[n++] = peakByte(inPeaks[i]);
    for (int i = 0; i < outputCount; ++i) out[n++] = peakByte(outPeaks[i]);
    for (int i = 0; i < stripCount; ++i) out[n++] = reductionByte(reductionDb[i]);
    out[n++] = 0xF7;
    return n;
}

struct Status {
    std::uint8_t version = proto::version;
    std::uint8_t boards = 0;      ///< 8x8 boards found
    std::uint8_t kHz = 0;         ///< sample rate, rounded
    std::uint8_t cpu = 0;         ///< audio CPU, % (peak)
    std::uint8_t psramMb = 0;
    std::uint8_t stored = 0;      ///< 1: the settings came from EEPROM at power-on
};

inline std::size_t buildStatus(std::uint8_t* out, const Status& s)
{
    std::size_t n = head(out, status);
    for (std::uint8_t b : {s.version, s.boards, s.kHz, s.cpu, s.psramMb, s.stored}) out[n++] = b & 0x7F;
    out[n++] = 0xF7;
    return n;
}

inline bool readStatus(const Message& m, Status& s)
{
    if (m.command != status || m.bodyLength < 6) return false;
    s = Status{m.body[0], m.body[1], m.body[2], m.body[3], m.body[4], m.body[5]};
    return true;
}

}  // namespace gmix::proto
