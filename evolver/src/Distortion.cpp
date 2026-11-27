#include "Distortion.hpp"

#include <cmath>

namespace evolver {

namespace {

/// The output distortion as the hardware measures (tools/compare, 2026-11-27): a large drive
/// into a fixed ceiling, no make-up. A saw through cutoff 100 comes up 27.7 dB at amount 20 and
/// barely more beyond (28.8 dB at 80): from a few steps in, the signal sits on the ceiling.
constexpr float drivePerStep = 2.8f;   ///< extra gain per step of amount (1 - 99)
constexpr float ceiling = 1.25f;       ///< where it clips, in the voice's units

}  // namespace

void Distortion::set(float amount) {
    const float clamped = amount < 0.0f ? 0.0f : (amount > 1.0f ? 1.0f : amount);
    bypass = clamped <= 0.0f;
    drive = 1.0f + clamped * 99.0f * drivePerStep;
    makeUp = 1.0f;
}

float Distortion::process(float in) const {
    if (bypass) return in;
    const float z = in * drive / ceiling;
    const float z2 = z * z;
    return ceiling * z / std::sqrt(std::sqrt(1.0f + z2 * z2));   // z / (1 + z^4)^(1/4): soft knee, firm ceiling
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
