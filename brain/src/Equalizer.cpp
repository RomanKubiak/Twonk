#include "Equalizer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

/// @file Equalizer.cpp
/// @brief The console EQ (Equalizer.hpp).

namespace fx {

namespace {

constexpr float pi = 3.14159265358979f;
constexpr float eqRangeDb = 15.0f;          ///< Boost or cut at either end of a band's travel.
constexpr float eqLowShelfHz = 120.0f;
constexpr float eqHighShelfHz = 8000.0f;
float eqGainDb(float value) { return (value - 0.5f) * 2.0f * eqRangeDb; }
float eqMidHz(float value) { return 100.0f * std::pow(100.0f, value); }          // 100 Hz .. 10 kHz
float eqLowCutHz(float value) { return 20.0f * std::pow(50.0f, value); }         // off .. 1 kHz
float eqHighCutHz(float value) { return 1000.0f * std::pow(20.0f, value); }      // 1 kHz .. off

enum class Shape { lowShelf, peak, highShelf, highPass, lowPass };

/// @brief RBJ cookbook coefficients, normalized by a0.
void design(Biquad& s, Shape shape, float hz, float gainDb, float q, float rate)
{
    const float w = 2.0f * pi * std::min(hz, rate * 0.45f) / rate;
    const float cw = std::cos(w), sw = std::sin(w);
    const float alpha = sw / (2.0f * q);
    const float a = std::pow(10.0f, gainDb / 40.0f);
    float b0, b1, b2, a0, a1, a2;
    switch (shape) {
    case Shape::peak:
        b0 = 1 + alpha * a; b1 = -2 * cw; b2 = 1 - alpha * a; a0 = 1 + alpha / a; a1 = -2 * cw; a2 = 1 - alpha / a;
        break;
    case Shape::lowShelf: {
        const float sq = 2.0f * std::sqrt(a) * alpha;
        b0 = a * ((a + 1) - (a - 1) * cw + sq); b1 = 2 * a * ((a - 1) - (a + 1) * cw); b2 = a * ((a + 1) - (a - 1) * cw - sq);
        a0 = (a + 1) + (a - 1) * cw + sq; a1 = -2 * ((a - 1) + (a + 1) * cw); a2 = (a + 1) + (a - 1) * cw - sq;
        break;
    }
    case Shape::highShelf: {
        const float sq = 2.0f * std::sqrt(a) * alpha;
        b0 = a * ((a + 1) + (a - 1) * cw + sq); b1 = -2 * a * ((a - 1) + (a + 1) * cw); b2 = a * ((a + 1) + (a - 1) * cw - sq);
        a0 = (a + 1) - (a - 1) * cw + sq; a1 = 2 * ((a - 1) - (a + 1) * cw); a2 = (a + 1) - (a - 1) * cw - sq;
        break;
    }
    case Shape::highPass:
        b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
        break;
    default:  // lowPass
        b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
        break;
    }
    s.b0 = b0 / a0; s.b1 = b1 / a0; s.b2 = b2 / a0; s.a1 = a1 / a0; s.a2 = a2 / a0;
}

void runSection(Biquad& s, float* __restrict left, float* __restrict right, unsigned int frames)
{
    const float b0 = s.b0, b1 = s.b1, b2 = s.b2, a1 = s.a1, a2 = s.a2;
    float* channels[2] = {left, right};
    for (int c = 0; c < 2; ++c) {
        float z1 = s.z1[static_cast<std::size_t>(c)], z2 = s.z2[static_cast<std::size_t>(c)];
        float* x = channels[c];
        for (unsigned int i = 0; i < frames; ++i) {
            const float in = x[i];
            const float out = b0 * in + z1;
            z1 = b1 * in - a1 * out + z2;
            z2 = b2 * in - a2 * out;
            x[i] = out;
        }
        s.z1[static_cast<std::size_t>(c)] = z1;
        s.z2[static_cast<std::size_t>(c)] = z2;
    }
}

void hz(float f, char* out, std::size_t size)
{
    if (f >= 1000.0f)
        std::snprintf(out, size, "%.1fk", static_cast<double>(f) / 1000.0);
    else
        std::snprintf(out, size, "%.0fHz", static_cast<double>(f));
}

}  // namespace

void Equalizer::configure(const float* values)
{
    std::array<float, eqValueCount> v;
    std::copy(values, values + eqValueCount, v.begin());
    if (v == cached)
        return;
    const float rate = sampleRate;
    auto band = [&](std::size_t i, bool on, Shape shape, float f, float gainDb, float q) {
        const bool was = sections[i].active;
        sections[i].active = on;
        if (on)
            design(sections[i], shape, f, gainDb, q, rate);
        if (on && !was)
            sections[i].reset();
    };
    band(0, v[eqLowCut] > 0.001f, Shape::highPass, eqLowCutHz(v[eqLowCut]), 0.0f, 0.7071f);
    band(1, std::fabs(eqGainDb(v[eqLow])) > 0.05f, Shape::lowShelf, eqLowShelfHz, eqGainDb(v[eqLow]), 0.7071f);
    band(2, std::fabs(eqGainDb(v[eqMid])) > 0.05f, Shape::peak, eqMidHz(v[eqMidFreq]), eqGainDb(v[eqMid]), 0.9f);
    band(3, std::fabs(eqGainDb(v[eqHigh])) > 0.05f, Shape::highShelf, eqHighShelfHz, eqGainDb(v[eqHigh]), 0.7071f);
    band(4, v[eqHighCut] < 0.999f, Shape::lowPass, eqHighCutHz(v[eqHighCut]), 0.0f, 0.7071f);
    cached = v;
}

void Equalizer::reset()
{
    for (Biquad& s : sections)
        s.reset();
    cached.fill(-1.0f);
}

void Equalizer::process(float* left, float* right, unsigned int frames)
{
    for (Biquad& s : sections)
        if (s.active)
            runSection(s, left, right, frames);
}

void eqText(int which, float value, char* out, std::size_t size)
{
    switch (which) {
    case eqMidFreq: hz(eqMidHz(value), out, size); return;
    case eqLowCut: if (value <= 0.001f) std::snprintf(out, size, "OFF"); else hz(eqLowCutHz(value), out, size); return;
    case eqHighCut: if (value >= 0.999f) std::snprintf(out, size, "OFF"); else hz(eqHighCutHz(value), out, size); return;
    default: std::snprintf(out, size, "%+.1fdB", static_cast<double>(eqGainDb(value))); return;
    }
}

}  // namespace fx
