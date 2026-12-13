/// @file
/// @brief Control events handed from core 0 to the audio core.
#pragma once

#include <cstdint>

namespace odyssey {

/// @brief What a @ref Command does.
enum class CmdKind : std::uint8_t {
    noteOn,      ///< a = channel, b = note, c = velocity
    noteOff,     ///< a = channel, b = note
    bend,        ///< a = channel, c = bend + 8192 (so it stays unsigned)
    cc,          ///< a = channel, b = controller, c = value
    param,       ///< a = voice (or @ref globalVoice), b = Param id, c = 0..65535
    clockTick,   ///< c = time_us_32() when the pulse arrived
    clockStart,
    clockStop,
    testTone,    ///< c = the amplitude's bits (see Engine::setTestTone)
};

/// @brief One control event, as posted by core 0 and applied on core 1.
///
/// Deliberately a flat 12-byte POD with no pointers: it is copied into the ring
/// buffer by value, so there is nothing for the two cores to share but the
/// buffer itself.
struct Command {
    CmdKind kind = CmdKind::clockStop;
    std::uint8_t a = 0;
    std::uint16_t b = 0;
    std::uint32_t c = 0;
};

}  // namespace odyssey
