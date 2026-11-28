#include "Filter.hpp"

#include <cmath>

namespace evolver {

namespace {

/// Feedback at resonance 100 (4 pole). Fitted to the hardware (tools/compare, 2026-11-27):
/// at resonance 70 a cutoff on a saw's fundamental lifts it 7.6 dB above the open filter while
/// the passband drops 7 dB, which an ideal four-pole ladder gives with k = 3.36 and an input
/// make-up of 1.95 - so k = 4.8 x resonance, which reaches 4, where the loop sings on its own,
/// at resonance 83: the unit starts to oscillate between 80 and 90.
constexpr float fourPoleMaxK = 4.8f;
/// Two poles never reach the half turn of phase the loop needs; this only shapes the peak.
constexpr float twoPoleMaxK = 1.6f;
/// Input make-up per unit of feedback: what the feedback takes from the passband, partly given
/// back (the hardware loses 7 dB at k = 3.36, an uncompensated ladder would lose 12.6).
constexpr float makeUpPerK = 0.283f;
/// Where the feedback saturates: sets how loud the filter sings on its own (the hardware's
/// oscillation is about 10 dB above an open saw at osc level 50) and that it barely grows from
/// resonance 90 to 100 (1.4 dB on the unit).
constexpr float limit = 0.75f;

/// @brief The feedback's saturation: linear for small signals (so the tuning is exact), close
///        to a hard limit at +-limit (so the oscillation's level hardly depends on resonance).
float saturate(float x) {
    const float z = x / limit;
    const float z2 = z * z, z4 = z2 * z2, z8 = z4 * z4;
    return limit * z / std::sqrt(std::sqrt(std::sqrt(1.0f + z8)));   // z / (1 + z^8)^(1/8)
}

}  // namespace

void Filter::init(float fsHz) {
    fs = fsHz;
    for (float& s : stage) s = 0.0f;
}

void Filter::setCoeffs(float cutoffHz, float resonance, FilterPoles poles) {
    const float nyquist = fs * 0.45f;
    const float fc = cutoffHz < 10.0f ? 10.0f : (cutoffHz > nyquist ? nyquist : cutoffHz);
    const float gw = std::tan(3.14159265f * fc / fs);   // prewarped: the ladder tunes to fc exactly
    warped = gw;
    maxWarped = std::tan(3.14159265f * 0.45f);
    g = gw / (1.0f + gw);
    beta = 1.0f / (1.0f + gw);
    fourPole = poles == FilterPoles::twentyFourDb;
    const float depth = resonance < 0.0f ? 0.0f : (resonance > 1.0f ? 1.0f : resonance);
    k = depth * (fourPole ? fourPoleMaxK : twoPoleMaxK);
    // the unit's resonance gives out at the top: it still sings at 7.1 kHz (cutoff 128) but not
    // at 12 - 13 kHz (140, or a cutoff pushed there by the envelope or the keys)
    const float r = fc / 17000.0f, r2 = r * r;
    k /= 1.0f + r2 * r2;
    normalise = 1.0f + k * makeUpPerK;
}

float Filter::process(float in, float octaves) {
    // the cutoff moved this sample: tan(pi fc / fs) scaled as the frequency is (exact well below
    // Nyquist, where the audio modulation lives), the ladder run on it, then put back
    const float g0 = g, b0 = beta;
    float gw = warped * std::exp2(octaves);
    gw = gw > maxWarped ? maxWarped : gw;
    g = gw / (1.0f + gw);
    beta = 1.0f / (1.0f + gw);
    const float out = process(in);
    g = g0;
    beta = b0;
    return out;
}

float Filter::process(float in) {
    // zero-delay feedback ladder (one-pole TPT sections): the output solved for this sample from
    // the states, the feedback saturated, then the sections run on the input that gives
    // a whisper of noise (about -96 dB, below the unit's own floor), as any analog filter has: what a self-oscillation
    // grows from when nothing is playing into it
    noise = noise * 1664525u + 1013904223u;
    const float x = in * normalise + static_cast<float>(static_cast<std::int32_t>(noise)) * 7.5e-15f;
    float u;
    if (fourPole) {
        const float s = beta * (g * (g * (g * stage[0] + stage[1]) + stage[2]) + stage[3]);
        const float g4 = g * g * g * g;
        const float linear = (x - k * s) / (1.0f + k * g4);   // the loop solved, small signal
        u = x - k * saturate(g4 * linear + s);
    } else {
        const float s = beta * (g * stage[0] + stage[1]);
        const float linear = (x - k * s) / (1.0f + k * g * g);
        u = x - k * saturate(g * g * linear + s);
    }
    float y = u;
    const int n = fourPole ? 4 : 2;
    for (int i = 0; i < n; i++) {   // y = G x + beta z ; z = 2y - z (trapezoidal one-pole)
        const float out = g * y + beta * stage[i];
        stage[i] = 2.0f * out - stage[i];
        y = out;
    }
    return y;
}

}  // namespace evolver
