#include "LadderFilter.hpp"

#include <algorithm>
#include <cmath>

/// @file LadderFilter.cpp
/// @brief The ladder filter (LadderFilter.hpp): juce_LadderFilter.cpp/.h of JUCE 8.0.6.

namespace ladder {

namespace {
constexpr float pi = 3.14159265358979f;
}  // namespace

void LadderFilter::Smoothed::reset(float rate, float seconds)
{
    steps = static_cast<int>(std::floor(seconds * rate));
    jump();
}

void LadderFilter::Smoothed::setTarget(float value)
{
    if (value == target)
        return;
    if (steps <= 0) {
        target = current = value;
        countdown = 0;
        return;
    }
    target = value;
    countdown = steps;
    step = (target - current) / static_cast<float>(countdown);
}

float LadderFilter::Smoothed::next()
{
    if (countdown <= 0)
        return target;
    --countdown;
    current = countdown == 0 ? target : current + step;
    return current;
}

namespace {

// JUCE: LookupTableTransform (tanh, -5, 5, 128 points), linearly interpolated, input clamped.
// At namespace scope: a function-local static would check its guard on every sample.
constexpr int saturationPoints = 128;
constexpr float saturationLow = -5.0f, saturationHigh = 5.0f;
const std::array<float, saturationPoints + 1> saturationTable = [] {
    std::array<float, saturationPoints + 1> t{};
    for (int i = 0; i < saturationPoints; ++i)
        t[static_cast<std::size_t>(i)] = std::tanh(saturationLow + (saturationHigh - saturationLow) * static_cast<float>(i) / static_cast<float>(saturationPoints - 1));
    t[saturationPoints] = t[saturationPoints - 1];  // guard point
    return t;
}();

}  // namespace

inline float LadderFilter::saturate(float x)
{
    constexpr float scaler = static_cast<float>(saturationPoints - 1) / (saturationHigh - saturationLow);
    constexpr float offset = -saturationLow * scaler;
    const float index = scaler * std::clamp(x, saturationLow, saturationHigh) + offset;
    const int i = static_cast<int>(index);
    const float f = index - static_cast<float>(i);
    const float* t = saturationTable.data() + i;
    return t[0] + f * (t[1] - t[0]);
}

void LadderFilter::setSampleRate(float rate)
{
    cutoffScaler = -2.0f * pi / rate;
    cutoffSmoother.reset(rate, 0.05f);
    resonanceSmoother.reset(rate, 0.05f);
    setCutoff(cutoffHz);
    setResonance(resonance);
    setDrive(drive);
    if (mode < 0)
        setMode(lp24);
    cutoffSmoother.jump();
    resonanceSmoother.jump();
}

void LadderFilter::setMode(int newMode)
{
    if (newMode == mode)
        return;
    switch (newMode) {
    case lp12: mix = {0, 0, 1, 0, 0}; comp = 0.5f; break;
    case hp12: mix = {1, -2, 1, 0, 0}; comp = 0.0f; break;
    case bp12: mix = {0, 1, -1, 0, 0}; comp = 0.5f; break;
    case hp24: mix = {1, -4, 6, -4, 1}; comp = 0.0f; break;
    case bp24: mix = {0, 0, 1, -2, 1}; comp = 0.5f; break;
    default: mix = {0, 0, 0, 0, 1}; comp = 0.5f; newMode = lp24; break;
    }
    for (float& a : mix)
        a *= 1.2f;  // JUCE's output gain
    mode = newMode;
    reset();
}

void LadderFilter::setCutoff(float hz)
{
    cutoffHz = hz;
    cutoffSmoother.setTarget(std::exp(cutoffHz * cutoffScaler));
}

void LadderFilter::setResonance(float amount)
{
    resonance = amount;
    resonanceSmoother.setTarget(0.1f + std::clamp(amount, 0.0f, 1.0f) * 0.9f);  // jmap (r, 0.1, 1)
}

void LadderFilter::setDrive(float newDrive)
{
    drive = newDrive;
    gain = std::pow(drive, -2.642f) * 0.6103f + 0.3903f;
    drive2 = drive * 0.04f + 0.96f;
    gain2 = std::pow(drive2, -2.642f) * 0.6103f + 0.3903f;
}

void LadderFilter::reset()
{
    for (std::array<float, 5>& s : state)
        s.fill(0.0f);
    cutoffSmoother.jump();
    resonanceSmoother.jump();
    cutoffTransform = cutoffSmoother.target;
    scaledResonance = resonanceSmoother.target;
}

void LadderFilter::processBlock(float* __restrict left, float* __restrict right, unsigned int frames, bool mono,
                                float feedback, float wet, float dcCoef, std::array<float, 2>& lastOut, std::array<float, 2>& dcOut)
{
    // every value the compiler would otherwise reload after each store to the buffers, copied into locals
    std::array<float, 5> s0 = state[0], s1 = state[1];
    const float m0 = mix[0], m1 = mix[1], m2 = mix[2], m3 = mix[3], m4 = mix[4];
    const float gainL = gain, driveL = drive, gain2L = gain2, drive2L = drive2, compL = comp;
    float last0 = lastOut[0], last1 = lastOut[1], dc0 = dcOut[0], dc1 = dcOut[1];
    Smoothed cutoffS = cutoffSmoother, resoS = resonanceSmoother;
    float a1 = cutoffTransform, res = scaledResonance;

    auto stage = [&](std::array<float, 5>& s, float input) {
        const float g = a1 * -1.0f + 1.0f;
        const float b0 = g * 0.76923076923f;
        const float b1 = g * 0.23076923076f;
        const float dx = gainL * saturate(driveL * input);
        const float a = dx + res * -4.0f * (gain2L * saturate(drive2L * s[4]) - dx * compL);
        const float b = b1 * s[0] + a1 * s[1] + b0 * a;
        const float c = b1 * s[1] + a1 * s[2] + b0 * b;
        const float d = b1 * s[2] + a1 * s[3] + b0 * c;
        const float e = b1 * s[3] + a1 * s[4] + b0 * d;
        s = {a, b, c, d, e};
        return a * m0 + b * m1 + c * m2 + d * m3 + e * m4;
    };

    for (unsigned int i = 0; i < frames; ++i) {
        a1 = cutoffS.next();
        res = resoS.next();
        const float dryL = left[i];
        dc0 += dcCoef * (last0 - dc0);
        const float y0 = stage(s0, dryL + feedback * (last0 - dc0));
        last0 = y0;
        left[i] = dryL + wet * (y0 - dryL);
        if (mono) {
            right[i] = left[i];
            continue;
        }
        const float dryR = right[i];
        dc1 += dcCoef * (last1 - dc1);
        const float y1 = stage(s1, dryR + feedback * (last1 - dc1));
        last1 = y1;
        right[i] = dryR + wet * (y1 - dryR);
    }
    if (mono) {  // both channels stay in step, so stereo can pick up where mono left off
        s1 = s0;
        last1 = last0;
        dc1 = dc0;
    }
    state[0] = s0;
    state[1] = s1;
    lastOut = {last0, last1};
    dcOut = {dc0, dc1};
    cutoffSmoother = cutoffS;
    resonanceSmoother = resoS;
    cutoffTransform = a1;
    scaledResonance = res;
}

}  // namespace ladder
