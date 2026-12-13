/// @file
/// @brief Per-voice distortion / overdrive with several device models.
#pragma once

#include "Patch.hpp"

namespace odyssey {

/// @brief Waveshaping distortion: clip, diode and germanium curves, plus three
/// models taken from real circuits - a ProCo RAT, a Sovtek "green Russian" Big
/// Muff, and the diode wavefolder from this project's own Eurorack module.
///
/// The first three are hand-drawn curves. The last three are not: each was
/// netlisted in ngspice from a schematic, swept, and the resulting curve fitted
/// to something cheap enough to run per sample. A memoryless curve on its own
/// cannot tell a RAT from a Big Muff - cascaded saturators just collapse into
/// another saturator - so what separates them here is the filtering around the
/// clipper, which is where both pedals actually get their voice.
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
    void recalc(const DrivePatch& p);

    float fs = 48000.0f;

    // Cached coefficients, recomputed only when drive/tone/model move. The
    // control rate is 3 kHz, so this keeps the divides out of the sample loop.
    DriveModel lastModel = DriveModel::none;
    float lastDrive = -1.0f;
    float lastTone = -1.0f;

    float ratGain = 0.0f;       ///< the distortion pot, in ohms
    float ratA1 = 0.0f;         ///< 60.5 Hz leg (560R + 4.7uF)
    float ratA2 = 0.0f;         ///< 1540 Hz leg (47R + 2.2uF)
    float ratA3 = 0.0f;         ///< the 100 pF across the pot
    float ratSlewMax = 0.0f;    ///< volts per sample the LM308 can manage
    float ratFiltA = 0.0f;      ///< the FILTER pot into 3300 pF
    float muffIn = 0.0f;        ///< the SUSTAIN pot
    float muffHpA = 0.0f;       ///< 63 Hz stage input
    float muffLpA = 0.0f;       ///< 2295 Hz stage output
    float toneHpA = 0.0f;       ///< 1855 Hz treble leg
    float toneLpA = 0.0f;       ///< 796 Hz bass leg
    float foldGain = 0.0f;
    float genericToneA = 0.0f;

    // Filter state.
    float ratHp1 = 0.0f, ratHp2 = 0.0f, ratLp = 0.0f, ratPrev = 0.0f, ratFilt = 0.0f;
    float muffHp[2] = {0.0f, 0.0f};
    float muffLp[2] = {0.0f, 0.0f};
    float muffPrev[2] = {0.0f, 0.0f};
    float toneHp = 0.0f, tonePrev = 0.0f, toneBass = 0.0f;
    float toneLp = 0.0f;
    float dc = 0.0f, dcPrevIn = 0.0f;
};

}  // namespace odyssey
