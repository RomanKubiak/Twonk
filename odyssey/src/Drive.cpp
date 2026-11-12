#include "Drive.hpp"

#include "Fast.hpp"

#include <algorithm>
#include <cmath>

namespace odyssey {

namespace {

float soft(float x) { return fast::tanh(x); }
float expfNeg(float x) { return fast::exp(-std::fabs(x)); }

/// @brief Asymmetric diode clipper: positive half softer than the negative.
float diode(float x) {
    float pos = 1.0f - expfNeg(x);
    float neg = -(1.0f - expfNeg(-x * 1.6f));
    return x >= 0.0f ? pos : neg;
}

/// @brief Low turn-on soft knee with even-harmonic bias (fuzz-face-ish).
float germanium(float x) {
    float b = x + 0.1f;
    float y = b / (1.0f + std::fabs(b * 1.8f));
    return y - 0.1f / (1.0f + 0.18f);
}

/// @brief ProCo RAT: high gain into a near-hard clip.
float rat(float x) {
    float y = soft(x * 2.0f);
    return std::clamp(y, -0.9f, 0.9f);
}

/// @brief Big Muff: two cascaded soft-clip stages.
float bigMuff(float x) {
    float s1 = soft(x * 1.5f);
    return soft(s1 * 2.0f);
}

float shape(float x, DriveModel model) {
    switch (model) {
        case DriveModel::clip:      return std::clamp(x, -1.0f, 1.0f);
        case DriveModel::diode:     return diode(x);
        case DriveModel::germanium: return germanium(x);
        case DriveModel::rat:       return rat(x);
        case DriveModel::bigMuff:   return bigMuff(x);
        case DriveModel::none:      break;
    }
    return x;
}

}  // namespace

void Drive::init(float fsHz) {
    fs = fsHz;
    toneLp = 0.0f;
    dc = 0.0f;
    dcPrevIn = 0.0f;
}

float Drive::process(float in, const DrivePatch& p) {
    if (p.model == DriveModel::none || p.drive <= 0.0f) return in;

    float g = 1.0f + p.drive * 24.0f;
    float y = shape(in * g, p.model);

    // Tone: tilt between a low-passed copy and the raw signal.
    float fc = 300.0f + p.tone * 6000.0f;
    float a = fc / (fc + fs * 0.1592f);
    toneLp += a * (y - toneLp);
    y = toneLp + p.tone * (y - toneLp);

    // DC blocker (the asymmetric models add offset).
    float hp = y - dcPrevIn + 0.995f * dc;
    dcPrevIn = y;
    dc = hp;

    return hp * p.level;
}

}  // namespace odyssey
