#include "Highpass.hpp"

#include <cmath>

namespace evolver {

void Highpass::init(float fsHz) {
    fs = fsHz;
    for (Section& s : section) { s.lastIn = 0.0f; s.lastOut = 0.0f; }
}

void Highpass::setCutoff(float cutoffHz) {
    bypass = cutoffHz <= 0.0f;
    if (bypass) return;
    const float nyquist = fs * 0.49f;
    const float fc = cutoffHz > nyquist ? nyquist : cutoffHz;
    // Bilinear one-pole highpass. The obvious shortcut - take what a one-pole
    // lowpass leaves behind - is a highpass too, but it only creeps up on unity
    // and was still 2 dB down three octaves above the corner.
    const float k = std::tan(3.14159265f * fc / fs);
    const float norm = 1.0f / (1.0f + k);
    gain = norm;
    pole = (1.0f - k) * norm;
}

float Highpass::process(float in) {
    if (bypass) return in;
    float value = in;
    for (Section& s : section) {
        const float out = gain * (value - s.lastIn) + pole * s.lastOut;
        s.lastIn = value;
        s.lastOut = out;
        value = out;
    }
    return value;
}

}  // namespace evolver
