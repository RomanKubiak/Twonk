#include "Osc.hpp"

#include <cmath>

namespace evolver {

void Osc::init(float fsHz) {
    fs = fsHz;
    phase = 0.0f;
    wrapped = false;
    triState = 0.0f;
}

float Osc::blep(float t, float increment) {
    if (t < increment) {
        const float x = t / increment;
        return x + x - x * x - 1.0f;
    }
    if (t > 1.0f - increment) {
        const float x = (t - 1.0f) / increment;
        return x * x + x + x + 1.0f;
    }
    return 0.0f;
}

void Osc::syncFrom(const Osc& master) {
    if (master.wrapped) {
        phase = 0.0f;
        triState = 0.0f;
    }
}

float Osc::render(float increment, AnalogWave wave, float pulseWidth) {
    phase += increment;
    wrapped = phase >= 1.0f;
    phase = wrapUnit(phase);

    switch (wave) {
        case AnalogWave::sawtooth:
            return 2.0f * phase - 1.0f - blep(phase, increment);
        case AnalogWave::pulse: {
            // the rising edge at phase 0 is corrected with +blep, the falling one at the width with
            // -blep (the saw's falling wrap takes -blep); and the DC a width other than half
            // leaves is taken off, so 0 % and 100 % are silence, as on the unit (shapes 3 and 102)
            const float width = pulseWidth < 0.0f ? 0.0f : (pulseWidth > 1.0f ? 1.0f : pulseWidth);
            float second = phase + 1.0f - width;
            second = wrapUnit(second);
            const float naive = phase < width ? 1.0f : -1.0f;
            // and 3 dB below the saw it would otherwise outweigh: the unit's square is 1.8 dB over its
            // saw, where full-height waves would give 4.8
            return 0.7f * (naive + blep(phase, increment) - blep(second, increment) - (2.0f * width - 1.0f));
        }
        case AnalogWave::triangle:
        case AnalogWave::sawTriangle: {
            // A square integrated is a triangle, and integrating the band-limited
            // square keeps the corners clean without a second correction table.
            float second = phase + 0.5f;
            second = wrapUnit(second);
            const float square = (phase < 0.5f ? 1.0f : -1.0f) + blep(phase, increment) - blep(second, increment);
            triState += 4.0f * increment * square;
            triState -= 0.0002f * triState;     // bleed off the integrator's offset
            if (wave == AnalogWave::triangle) return triState;
            const float saw = 2.0f * phase - 1.0f - blep(phase, increment);
            return 0.5f * (triState + saw);
        }
    }
    return 0.0f;
}

}  // namespace evolver
