#include "Filter.hpp"

#include <cmath>

namespace evolver {

namespace {

/// Resonance at which the four-pole loop reaches unity and sings on its own.
constexpr float selfOscillation = 4.0f;

/// @brief A cheap bounded nonlinearity for the feedback path.
float soften(float x) {
    return x / (1.0f + std::fabs(x) * 0.5f);
}

}  // namespace

void Filter::init(float fsHz) {
    fs = fsHz;
    for (float& s : stage) s = 0.0f;
}

void Filter::setCoeffs(float cutoffHz, float resonance, FilterPoles poles) {
    const float nyquist = fs * 0.49f;
    const float fc = cutoffHz < 10.0f ? 10.0f : (cutoffHz > nyquist ? nyquist : cutoffHz);
    g = 1.0f - std::exp(-6.2831853f * fc / fs);
    fourPole = poles == FilterPoles::twentyFourDb;
    // Two sections cannot reach 180 degrees, so the same feedback that sings at
    // four only ever colours at two; it is scaled back to match.
    const float depth = resonance < 0.0f ? 0.0f : (resonance > 1.0f ? 1.0f : resonance);
    k = depth * (fourPole ? selfOscillation : 1.6f);
    normalise = 1.0f + k * 0.5f;
}

float Filter::process(float in) {
    const float tap = fourPole ? stage[3] : stage[1];
    float u = in * normalise - soften(k * tap);

    stage[0] += g * (u - stage[0]);
    stage[1] += g * (stage[0] - stage[1]);
    if (!fourPole) return stage[1];
    stage[2] += g * (stage[1] - stage[2]);
    stage[3] += g * (stage[2] - stage[3]);
    return stage[3];
}

}  // namespace evolver
