/// @file
/// @brief Voice mixer: routes voices onto the stereo buses and FX sends.
#pragma once

#include "Patch.hpp"

namespace odyssey {

/// @brief Works out what each voice contributes to the stereo buses (route,
/// level, pan) and to the global chorus / BBD-delay sends. Overlapping voices
/// simply add, with the per-voice level acting as the mixer fader.
///
/// The gains only change when the patch does, so the engine asks for them once
/// per block and then multiply-accumulates the voice's samples itself.
class Mixer {
public:
    /// @brief A voice's contribution to each bus, per unit of its output.
    struct Gains {
        float left = 0.0f;
        float right = 0.0f;
        float chorus = 0.0f;
        float delay = 0.0f;
    };

    /// @brief The bus gains for one voice's routing.
    /// @param o the voice's output routing.
    /// @return the gains.
    static Gains gainsFor(const OutPatch& o);
};

}  // namespace odyssey
