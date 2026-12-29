#include "Distortion.hpp"

#include <cmath>

namespace evolver {

namespace {

/// The output distortion as the hardware measures (tools/compare, 2026-11-27): a drive into a
/// fixed ceiling, no make-up. Amount 1 is the noise gate alone (no gain); from 2 the drive is
/// plain gain - the tone unchanged - until the ceiling is reached near 20: +4.9 dB at 2, +11.3
/// at 5, +19.3 at 10, +25.3 at 15. Beyond, the signal sits on the ceiling (28.8 dB at 80) and
/// the drive only hardens the clipping. dB at 0, 1, 2, 3, 4, 5, 6, 8, 10, 12, 15, 20, 30, 40,
/// 60, 80, 99 (above 20 extrapolated).
constexpr float stepAt[17] = {0, 1, 2, 3, 4, 5, 6, 8, 10, 12, 15, 20, 30, 40, 60, 80, 99};
constexpr float gainDb[17] = {0, 0, 4.9f, 7.3f, 9.4f, 11.3f, 13.1f, 16.3f, 19.3f, 21.9f, 25.3f, 29.5f, 33, 35, 38, 40, 42};
constexpr float ceiling = 1.77f;       ///< where it clips, in the voice's units

/// From amount 2 up a lowpass comes in whatever the level, a saw at osc level 30 or 100 alike: -3 dB
/// at 5.9 kHz, -7.6 at 8.4, -27 at 16.8, which is a two-pole Butterworth through the bilinear
/// transform at 48 kHz within half a dB at nineteen harmonics (evo_sound.py parts3, 2026-12-27).
/// tan(pi x 5920 / 48000) and what follows from it:
constexpr float g = 0.40803f, root2 = 1.41421356f;
constexpr float norm = 1.0f / (1.0f + root2 * g + g * g);
constexpr float b0 = g * g * norm, a1 = 2.0f * (g * g - 1.0f) * norm, a2 = (1.0f - root2 * g + g * g) * norm;

}  // namespace

void Distortion::set(float amount) {
    const float clamped = amount < 0.0f ? 0.0f : (amount > 1.0f ? 1.0f : amount);
    bypass = clamped <= 0.0f;
    const float a = clamped * 99.0f;
    int i = 0;
    while (i < 15 && a > stepAt[i + 1]) i++;
    const float t = (a - stepAt[i]) / (stepAt[i + 1] - stepAt[i]);
    drive = std::pow(10.0f, (gainDb[i] + (gainDb[i + 1] - gainDb[i]) * t) / 20.0f);
    makeUp = 1.0f;
    dark = a > 1.5f;
}

float Distortion::process(float in, int channel) {
    if (bypass) return in;
    const float z = in * drive / ceiling;
    const float z2 = z * z;
    const float x = ceiling * z / std::sqrt(std::sqrt(1.0f + z2 * z2));   // z / (1 + z^4)^(1/4): soft knee, firm ceiling
    if (!dark) return x;
    const float y = b0 * x + s1[channel];
    s1[channel] = 2.0f * b0 * x - a1 * y + s2[channel];
    s2[channel] = b0 * x - a2 * y;
    return y;
}

void Hack::set(int steps) {
    const int clamped = steps < 0 ? 0 : (steps > 14 ? 14 : steps);
    if (clamped == 0) { quantum = 0.0f; inverse = 0.0f; return; }
    // Each step takes one more bit off a sixteen-bit word, so fourteen leaves
    // two bits: four amplitude steps across the whole range.
    const float bits = 16.0f - static_cast<float>(clamped);
    const float levels = std::exp2(bits);
    quantum = 2.0f / levels;
    inverse = levels * 0.5f;
}

float Hack::process(float in) const {
    if (quantum <= 0.0f) return in;
    // Truncate, as a shift does; rounding here would be a kinder machine than
    // the one being copied.
    return std::floor(in * inverse) * quantum;
}

}  // namespace evolver
