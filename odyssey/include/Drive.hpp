/// @file
/// @brief Per-voice distortion / overdrive with several device models.
#pragma once

#include "Patch.hpp"

namespace odyssey {

/// @brief Waveshaping distortion: clip, diode, germanium, RAT and Big Muff
/// models, with a tone tilt and a DC blocker.
///
/// @note The model curves are first-order emulations; the knee/tone constants
/// are plausible but not yet calibrated to the real circuits.
class Drive {
public:
    /// @brief Prepare for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Shape one sample according to @p p.
    /// @param in input sample.
    /// @param p drive settings.
    /// @return the distorted, tone-shaped, level-scaled sample.
    float process(float in, const DrivePatch& p);

private:
    float fs = 48000.0f;
    float toneLp = 0.0f;        ///< one-pole state for the tone control
    float dc = 0.0f;            ///< DC-blocker state
    float dcPrevIn = 0.0f;
};

}  // namespace odyssey
