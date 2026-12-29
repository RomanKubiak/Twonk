#include "Plate.hpp"

#include <algorithm>
#include <cmath>

/// @file Plate.cpp
/// @brief Dattorro's plate (Plate.hpp).

namespace plate {

namespace {

constexpr float pi = 3.14159265358979f;
// Dattorro's lengths, in samples at 29761 Hz
constexpr float plateRate = 29761.0f;
constexpr int in1Len = 142, in2Len = 107, in3Len = 379, in4Len = 277;
constexpr int ap1LLen = 672, d1LLen = 4453, ap2LLen = 1800, d2LLen = 3720;
constexpr int ap1RLen = 908, d1RLen = 4217, ap2RLen = 2656, d2RLen = 3163;
constexpr float excursion = 16.0f;   ///< the modulated allpasses' swing, at the top of MOD
constexpr float inDiffusion1 = 0.75f, inDiffusion2 = 0.625f, tankDiffusion1 = 0.70f;
constexpr float lfoHz = 1.0f;

unsigned int powerOfTwoAbove(unsigned int n)
{
    unsigned int p = 1;
    while (p < n) p <<= 1;
    return p;
}

}  // namespace

void Plate::Line::allocate(unsigned int samples)
{
    data.assign(powerOfTwoAbove(samples + 2), 0.0f);
    mask = static_cast<unsigned int>(data.size()) - 1;
    pos = 0;
}

void Plate::Line::clear()
{
    std::fill(data.begin(), data.end(), 0.0f);
}

float Plate::Line::tapFrac(float ago) const
{
    const auto whole = static_cast<unsigned int>(ago);
    const float frac = ago - static_cast<float>(whole);
    const float a = tap(whole), b = tap(whole + 1);
    return a + frac * (b - a);
}

void Plate::prepare(float newRate)
{
    rate = newRate;
    scale = rate / plateRate;
    const auto len = [this](float samples) { return static_cast<unsigned int>(std::ceil(samples * scale)) + 4; };
    pre.allocate(static_cast<unsigned int>(maxPredelay * rate) + 2);
    in1.allocate(len(in1Len));
    in2.allocate(len(in2Len));
    in3.allocate(len(in3Len));
    in4.allocate(len(in4Len));
    ap1L.allocate(len(ap1LLen + excursion));
    ap1R.allocate(len(ap1RLen + excursion));
    d1L.allocate(len(d1LLen));
    d1R.allocate(len(d1RLen));
    ap2L.allocate(len(ap2LLen));
    ap2R.allocate(len(ap2RLen));
    d2L.allocate(len(d2LLen));
    d2R.allocate(len(d2RLen));
    reset();
}

void Plate::reset()
{
    for (Line* line : {&pre, &in1, &in2, &in3, &in4, &ap1L, &d1L, &ap2L, &d2L, &ap1R, &d1R, &ap2R, &d2R})
        line->clear();
    band = dampL = dampR = 0.0f;
}

void Plate::process(float* left, float* right, unsigned int frames, const float* values)
{
    if (d2R.data.empty())
        return;
    const float decay = 0.2f + 0.78f * values[pDecay];
    const float damping = 0.9f * values[pDamp];
    const float bandwidth = 1.0f - 0.5f * damping;   // the input dulls with the tank
    const float diffusion2 = std::clamp(decay + 0.15f, 0.25f, 0.5f);
    const unsigned int predelay = static_cast<unsigned int>(values[pPredelay] * maxPredelay * rate);
    // SIZE shortens the tank: the same structure, a smaller room
    const float room = scale * (0.4f + 0.6f * values[pSize]);
    const auto at = [room](int samples) { return std::max(1u, static_cast<unsigned int>(static_cast<float>(samples) * room)); };
    const unsigned int i1 = std::max(1u, static_cast<unsigned int>(in1Len * scale));
    const unsigned int i2 = std::max(1u, static_cast<unsigned int>(in2Len * scale));
    const unsigned int i3 = std::max(1u, static_cast<unsigned int>(in3Len * scale));
    const unsigned int i4 = std::max(1u, static_cast<unsigned int>(in4Len * scale));
    const float a1L = static_cast<float>(ap1LLen) * room, a1R = static_cast<float>(ap1RLen) * room;
    const unsigned int l1 = at(d1LLen), l2 = at(ap2LLen), l3 = at(d2LLen);
    const unsigned int r1 = at(d1RLen), r2 = at(ap2RLen), r3 = at(d2RLen);
    const float swing = excursion * scale * values[pMod];
    const float mix = values[pMix];
    const float lfoStep = lfoHz / rate;
    constexpr float twoPi = 2.0f * pi;

    for (unsigned int n = 0; n < frames; ++n) {
        // the input: mono, predelayed, band-limited, then diffused
        pre.write(0.5f * (left[n] + right[n]));
        band += bandwidth * (pre.tap(predelay) - band);
        float x = allpass(in1, band, in1.tap(i1), -inDiffusion1);
        x = allpass(in2, x, in2.tap(i2), -inDiffusion1);
        x = allpass(in3, x, in3.tap(i3), -inDiffusion2);
        x = allpass(in4, x, in4.tap(i4), -inDiffusion2);

        // the tank: each half takes the input and the other half's output
        lfo += lfoStep;
        if (lfo >= 1.0f) lfo -= 1.0f;
        const float modL = swing * (1.0f + std::sin(twoPi * lfo)) * 0.5f;
        const float modR = swing * (1.0f + std::cos(twoPi * lfo)) * 0.5f;
        const float fromR = d2R.tap(r3), fromL = d2L.tap(l3);

        float a = allpass(ap1L, x + decay * fromR, ap1L.tapFrac(a1L + modL), tankDiffusion1);
        d1L.write(a);
        dampL += (1.0f - damping) * (d1L.tap(l1) - dampL);
        a = allpass(ap2L, decay * dampL, ap2L.tap(l2), -diffusion2);
        d2L.write(a);

        float b = allpass(ap1R, x + decay * fromL, ap1R.tapFrac(a1R + modR), tankDiffusion1);
        d1R.write(b);
        dampR += (1.0f - damping) * (d1R.tap(r1) - dampR);
        b = allpass(ap2R, decay * dampR, ap2R.tap(r2), -diffusion2);
        d2R.write(b);

        // seven taps a side, as in the paper's table
        const float outL = 0.6f * (d1R.tap(at(266)) + d1R.tap(at(2974)) - ap2R.tap(at(1913)) + d2R.tap(at(1996))
                                   - d1L.tap(at(1990)) - ap2L.tap(at(187)) - d2L.tap(at(1066)));
        const float outR = 0.6f * (d1L.tap(at(353)) + d1L.tap(at(3627)) - ap2L.tap(at(1228)) + d2L.tap(at(2673))
                                   - d1R.tap(at(2111)) - ap2R.tap(at(335)) - d2R.tap(at(121)));
        left[n] += mix * (outL - left[n]);
        right[n] += mix * (outR - right[n]);
    }
}

}  // namespace plate
