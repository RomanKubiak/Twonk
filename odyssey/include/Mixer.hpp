/// @file
/// @brief Voice mixer: routes voices onto the stereo buses and FX sends.
#pragma once

#include "Patch.hpp"

namespace odyssey {

/// @brief Accumulates each voice's mono output onto the stereo buses (route,
/// level, pan) and the global chorus / BBD-delay send buses. Overlapping voices
/// simply add, with the per-voice level acting as the mixer fader.
class Mixer {
public:
    /// @brief Reset all buses to silence (call once per sample).
    void clear() { leftBus = rightBus = chorusBus = delayBus = 0.0f; }

    /// @brief Add one voice's mono sample per its routing.
    /// @param s the voice sample.
    /// @param o the voice's output routing.
    void add(float s, const OutPatch& o);

    float left() const { return leftBus; }          ///< main left bus
    float right() const { return rightBus; }         ///< main right bus
    float chorusSend() const { return chorusBus; }   ///< mono chorus send
    float delaySend() const { return delayBus; }     ///< mono delay send

private:
    float leftBus = 0.0f;
    float rightBus = 0.0f;
    float chorusBus = 0.0f;
    float delayBus = 0.0f;
};

}  // namespace odyssey
