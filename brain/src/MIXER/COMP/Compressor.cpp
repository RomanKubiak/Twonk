#include "Compressor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

/// @file Compressor.cpp
/// @brief The compressor (Compressor.hpp).

namespace fx {

namespace {

float compThresholdDb(float value) { return -60.0f + 60.0f * value; }
/// @brief Ratio from 1:1 up; the top of the range is infinity (returned as 0 slope).
float compSlope(float value) { return value >= 0.99f ? 0.0f : std::pow(1.0f - value, 2.0f); }  // 1/ratio
float compAttackSeconds(float value) { return value <= 0.001f ? 0.0f : 0.00002f * std::pow(5000.0f, value); }
float compReleaseSeconds(float value) { return 0.005f * std::pow(400.0f, value); }
float compMakeupDb(float value) { return 40.0f * value; }

/// @brief log2 to about 0.005 (0.03 dB), without the libm call: the compressor needs it every sample.
inline float fastLog2(float x)
{
    std::uint32_t bits;
    x = std::max(x, 1e-12f);
    std::memcpy(&bits, &x, sizeof bits);
    const float exponent = static_cast<float>(static_cast<int>((bits >> 23) & 255u) - 128);
    bits = (bits & 0x007FFFFFu) | 0x3F800000u;
    float m;
    std::memcpy(&m, &bits, sizeof m);
    return exponent + (-0.34484843f * m + 2.02466578f) * m - 0.67487759f;
}

/// @brief 2^p to about 1e-4 relative.
inline float fastExp2(float p)
{
    p = std::clamp(p, -126.0f, 126.0f);
    const float whole = std::floor(p);
    const float z = p - whole;
    const float poly = 1.0f + z * (0.69314718f + z * (0.24022651f + z * (0.05550411f + z * 0.00961813f)));
    const std::uint32_t bits = static_cast<std::uint32_t>(static_cast<int>(whole) + 127) << 23;
    float scale;
    std::memcpy(&scale, &bits, sizeof scale);
    return poly * scale;
}

constexpr float dbPerLog2 = 6.0205999f;

}  // namespace

float Compressor::process(float* __restrict left, float* __restrict right, unsigned int frames, const float* v, const float* key)
{
    const float threshold = compThresholdDb(v[compThreshold]);
    const float slope = compSlope(v[compRatio]);
    const float attackSeconds = compAttackSeconds(v[compAttack]);
    const float attack = attackSeconds > 0.0f ? std::exp(-1.0f / (attackSeconds * sampleRate)) : 0.0f;
    const float release = std::exp(-1.0f / (compReleaseSeconds(v[compRelease]) * sampleRate));
    const float makeup = compMakeupDb(v[compMakeup]);
    const float wet = v[compMix];
    float y = smoothed;
    float most = 0.0f;
    for (unsigned int i = 0; i < frames; ++i) {
        const float l = left[i], r = right[i];
        const float peak = key ? std::fabs(key[i]) : std::max(std::fabs(l), std::fabs(r));
        const float level = dbPerLog2 * fastLog2(peak);
        const float over = level - threshold;
        const float target = over > 0.0f ? -over * (1.0f - slope) : 0.0f;  // the gain change the static curve asks for
        const float coef = target < y ? attack : release;                    // more reduction: attack
        y = target + coef * (y - target);
        most = std::min(most, y);
        const float gain = fastExp2((y + makeup) * (1.0f / dbPerLog2));
        left[i] = l + wet * (l * gain - l);
        right[i] = r + wet * (r * gain - r);
    }
    smoothed = y;
    return -most;
}

void compText(int which, float value, char* out, std::size_t size)
{
    const auto ms = [&](float s) {
        if (s >= 1.0f) std::snprintf(out, size, "%.2fs", static_cast<double>(s));
        else if (s >= 0.001f) std::snprintf(out, size, "%.0fms", static_cast<double>(s) * 1000.0);
        else if (s > 0.0f) std::snprintf(out, size, "%.2fms", static_cast<double>(s) * 1000.0);
        else std::snprintf(out, size, "0");
    };
    switch (which) {
    case compThreshold: std::snprintf(out, size, "%.0fdB", static_cast<double>(compThresholdDb(value))); return;
    case compRatio:
        if (compSlope(value) == 0.0f) std::snprintf(out, size, "INF");
        else std::snprintf(out, size, "%.1f:1", static_cast<double>(1.0f / compSlope(value)));
        return;
    case compAttack: ms(compAttackSeconds(value)); return;
    case compRelease: ms(compReleaseSeconds(value)); return;
    case compMakeup: std::snprintf(out, size, "+%.1fdB", static_cast<double>(compMakeupDb(value))); return;
    default: std::snprintf(out, size, "%.0f%%", static_cast<double>(value) * 100.0); return;
    }
}

}  // namespace fx
