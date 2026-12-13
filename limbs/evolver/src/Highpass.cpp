#include "Highpass.hpp"

#include <cmath>

namespace evolver {

void Highpass::init(float fsHz) {
    fs = fsHz;
    for (Section& s : section) { s.ic1 = 0.0f; s.ic2 = 0.0f; }
}

void Highpass::setCutoff(float cutoffHz, float q) {
    const bool was = bypass;
    bypass = cutoffHz <= 0.0f;
    if (bypass) return;
    if (was) for (Section& s : section) { s.ic1 = 0.0f; s.ic2 = 0.0f; }   // coming in: from rest
    const float nyquist = fs * 0.45f;
    const float fc = cutoffHz > nyquist ? nyquist : cutoffHz;
    // trapezoidal state-variable filter (prewarped: the corner lands where it is asked)
    const float g = std::tan(3.14159265f * fc / fs);
    k = 1.0f / (q > 0.3f ? q : 0.3f);
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
}

float Highpass::process(float in) {
    if (bypass) return in;
    float value = in;
    for (Section& s : section) {
        const float v3 = value - s.ic2;
        const float v1 = a1 * s.ic1 + a2 * v3;
        const float v2 = s.ic2 + a2 * s.ic1 + a3 * v3;
        s.ic1 = 2.0f * v1 - s.ic1;
        s.ic2 = 2.0f * v2 - s.ic2;
        value = value - k * v1 - v2;
    }
    return value;
}

}  // namespace evolver
