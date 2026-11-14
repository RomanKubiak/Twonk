#include "Distortion.hpp"

#include <cmath>

namespace evolver {

namespace {

/// Where a silicon pair starts to conduct, from the swept curve.
constexpr float diodeKnee = 0.645f;

}  // namespace

void Distortion::set(float amount) {
    const float clamped = amount < 0.0f ? 0.0f : (amount > 1.0f ? 1.0f : amount);
    bypass = clamped <= 0.0f;
    drive = 1.0f + clamped * 24.0f;
    // Hold the level roughly steady as the drive comes up, so the control is
    // an amount of distortion rather than an amount of volume.
    makeUp = 1.0f / (diodeKnee + clamped * 0.35f);
}

float Distortion::process(float in) const {
    if (bypass) return in;
    const float driven = in * drive;
    const float ratio = driven / diodeKnee;
    return driven / std::sqrt(1.0f + ratio * ratio) * makeUp * diodeKnee;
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
