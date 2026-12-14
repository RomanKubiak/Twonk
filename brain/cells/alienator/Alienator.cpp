#include "Alienator.hpp"

#include <algorithm>
#include <cmath>

/// @file Alienator.cpp
/// @brief The decimator (see Alienator.hpp).

namespace alien {

namespace {

constexpr float pi = 3.14159265358979f;
constexpr std::uint32_t full = 4095;   ///< the 12-bit word's top

/// @brief tanh to a few 1e-3, bounded at +-1.
inline float softClip(float x)
{
    x = std::clamp(x, -3.0f, 3.0f);
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

std::uint32_t reverse12(std::uint32_t u)
{
    std::uint32_t r = 0;
    for (int i = 0; i < 12; ++i) r |= ((u >> i) & 1u) << (11 - i);
    return r;
}

}  // namespace

const char* modeName(int m)
{
    static const char* names[] = {"MAGNITUDE", "BINARY", "FOLD I", "FOLD II", "FOLD III", "FOLD IV", "SWAP I", "SWAP II"};
    return names[std::clamp(m, 0, modeCount - 1)];
}

float driveDb(float v) { return 30.0f * std::clamp(v, 0.0f, 1.0f); }
float rateHz(float v) { return 100.0f * std::pow(480.0f, std::clamp(v, 0.0f, 1.0f)); }
int depthBits(float v) { return 1 + static_cast<int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 11.0f)); }
float cutoffHz(float v) { return 40.0f * std::pow(450.0f, std::clamp(v, 0.0f, 1.0f)); }
float outputDb(float v) { return -24.0f + 36.0f * std::clamp(v, 0.0f, 1.0f); }

const char* periodName(int i)
{
    static const char* names[periodCount] = {"1/32", "1/16", "1/8T", "1/8", "1/4", "1/2", "1 BAR", "2 BARS"};
    return names[std::clamp(i, 0, periodCount - 1)];
}

double periodBeats(int i)
{
    static const double beats[periodCount] = {0.125, 0.25, 1.0 / 3.0, 0.5, 1.0, 2.0, 4.0, 8.0};
    return beats[std::clamp(i, 0, periodCount - 1)];
}

void Unit::prepare(float rate)
{
    fs = rate > 0.0f ? rate : 48000.0f;
    reset();
}

void Unit::reset()
{
    for (Channel& c : ch) c = Channel{};
    phase = 1.0;
    gate = 1.0f;
    toggled.store(0, std::memory_order_relaxed);
}

float Unit::filter(Channel& c, float x) const
{
    // a 2-pole state-variable low-pass (trapezoidal), its band state saturating so the
    // resonance sings without running away
    const float v3 = x - c.ic2;
    const float v1 = softClip(a1 * c.ic1 + a2 * v3);
    const float v2 = c.ic2 + a2 * c.ic1 + a3 * v3;
    c.ic1 = 2.0f * v1 - c.ic1;
    c.ic2 = 2.0f * v2 - c.ic2;
    return v2;
}

float Unit::convert(Channel& c, float x, int m, int bits, std::uint32_t& toggles) const
{
    // the converter: soft clipping into 12 bits, offset binary
    const float s = softClip(x);
    std::uint32_t u = static_cast<std::uint32_t>(std::clamp(std::lround((s * 0.5f + 0.5f) * static_cast<float>(full)), 0L, 4095L));
    switch (m) {
    case binary: u &= ~(1u << (12 - bits)); break;   // one bit plane out: BITS 12 the lowest, 1 the highest
    case fold1:
    case fold2:
    case fold3:
    case fold4: {
        const int b = 10 - (m - fold1);              // the bit whose weight it folds at
        const std::uint32_t low = (1u << b) - 1u;
        if (u & (1u << b)) u = (u & ~((low << 1) | 1u)) | (~u & low);   // past it: the bits under it mirrored
        break;
    }
    case swap1: u = ((u & 0x3Fu) << 6) | (u >> 6); break;
    case swap2: u = reverse12(u); break;
    default: break;
    }
    if (m != binary && bits < 12) u &= ~((1u << (12 - bits)) - 1u);   // BITS: the low ones truncated
    toggles |= u ^ c.last;
    c.last = u;
    return (static_cast<float>(u) + 0.5f) / 2048.0f - 1.0f;
}

void Unit::process(float* left, float* right, unsigned int frames, const float* v, double beat, double beatsPerFrame,
                   bool running)
{
    // the rhythm: on the transport's beat while it plays (a new block's beat taken as it comes;
    // a block processed in pieces carries its own count on), on its own count while stopped
    const bool rhythmic = v[rhythm] >= 0.5f;
    const double periodB = periodBeats(static_cast<int>(std::lround(v[period] * (periodCount - 1))));
    if (running && beat != lastBlockBeat) ownBeat = beat;
    lastBlockBeat = beat;
    const float fade = 1.0f / (0.004f * fs);   // 4 ms between on and off
    const float driveGain = std::pow(10.0f, driveDb(v[drive]) / 20.0f);
    const float outGain = std::pow(10.0f, outputDb(v[output]) / 20.0f) / std::max(1.0f, std::sqrt(driveGain));
    const double step = std::min<double>(1.0, rateHz(v[rate]) / fs);
    const int m = std::clamp(static_cast<int>(std::lround(v[mode] * (modeCount - 1))), 0, modeCount - 1);
    const int bits = depthBits(v[depth]);
    const bool post = v[orient] >= 0.5f;
    const float wet = std::clamp(v[mix], 0.0f, 1.0f);
    // the filter's coefficients for the block
    const float g = std::tan(pi * std::min(cutoffHz(v[cutoff]), 0.45f * fs) / fs);
    k = 2.0f - 1.96f * std::clamp(v[reso], 0.0f, 1.0f);
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
    const float dcR = 1.0f - 2.0f * pi * 10.0f / fs;
    std::uint32_t toggles = 0;
    float* io[2] = {left, right};
    for (unsigned int i = 0; i < frames; ++i) {
        phase += step;
        const bool sample = phase >= 1.0;
        if (sample) phase -= 1.0;
        ownBeat += beatsPerFrame;
        const float want = !rhythmic || std::fmod(ownBeat, periodB) < 0.5 * periodB ? 1.0f : 0.0f;
        gate += std::clamp(want - gate, -fade, fade);
        for (int c = 0; c < 2; ++c) {
            Channel& s = ch[c];
            const float dry = io[c][i];
            float x = dry * driveGain;
            if (!post) x = filter(s, x);
            if (sample) s.held = convert(s, x, m, bits, toggles);
            // the word's mean moves with the modes: no DC out
            float y = s.held - s.dcX + dcR * s.dcY;
            s.dcX = s.held;
            s.dcY = y;
            if (gate < 1.0f) y = softClip(x) + gate * (y - softClip(x));   // the rhythm's off half: the converter bypassed
            if (post) y = filter(s, y);
            io[c][i] = dry + wet * (y * outGain - dry);
        }
    }
    toggled.store(gate >= 0.5f ? (toggles | gateBit) : 0u, std::memory_order_relaxed);   // bypassed: its word is idle
}

}  // namespace alien
