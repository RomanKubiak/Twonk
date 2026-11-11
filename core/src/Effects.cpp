#include "Effects.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>

/// @file Effects.cpp
/// @brief The effect types and their processing.

namespace fx {

namespace {

constexpr float pi = 3.14159265358979f;
constexpr const char* ladderModes[] = {"LP12", "LP24", "HP12", "HP24", "BP12", "BP24"};
constexpr float minCutoff = 20.0f;
constexpr float maxCutoff = 20000.0f;
constexpr float maxDrive = 10.0f;      ///< Ladder drive at the top of its range (1 at the bottom).
constexpr float maxFeedback = 1.2f;    ///< Output fed back to the input at the top of the range.
constexpr float dcHz = 10.0f;          ///< Corner of the DC blocker in the feedback loop.

enum LadderParam { ladderMode, ladderCutoff, ladderReso, ladderDrive, ladderFeedback, ladderMix };
enum EqParam { eqLow, eqMid, eqMidFreq, eqHigh, eqLowCut, eqHighCut };
enum CompParam { compThreshold, compRatio, compAttack, compRelease, compMakeup, compMix };

constexpr float eqRangeDb = 15.0f;          ///< Boost or cut at either end of a band's travel.
constexpr float eqLowShelfHz = 120.0f;
constexpr float eqHighShelfHz = 8000.0f;
float eqGainDb(float value) { return (value - 0.5f) * 2.0f * eqRangeDb; }
float eqMidHz(float value) { return 100.0f * std::pow(100.0f, value); }          // 100 Hz .. 10 kHz
float eqLowCutHz(float value) { return 20.0f * std::pow(50.0f, value); }         // off .. 1 kHz
float eqHighCutHz(float value) { return 1000.0f * std::pow(20.0f, value); }      // 1 kHz .. off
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

float cutoffHz(float value) { return minCutoff * std::pow(maxCutoff / minCutoff, std::clamp(value, 0.0f, 1.0f)); }

const std::array<TypeInfo, typeCount>& types()
{
    static const std::array<TypeInfo, typeCount> list = [] {
        std::array<TypeInfo, typeCount> t{};
        t[none].name = "NONE";
        t[ladder].name = "LADDER";
        t[ladder].paramCount = 6;
        t[eq].name = "EQ";
        t[eq].paramCount = 6;
        t[eq].params = {{
            {"LOW", 0.5f, 0, nullptr}, {"MID", 0.5f, 0, nullptr}, {"MID FREQ", 0.5f, 0, nullptr},
            {"HIGH", 0.5f, 0, nullptr}, {"LOW CUT", 0.0f, 0, nullptr}, {"HIGH CUT", 1.0f, 0, nullptr},
        }};
        t[comp].name = "COMP";
        t[comp].paramCount = 6;
        t[comp].params = {{
            {"THRESH", 0.7f, 0, nullptr}, {"RATIO", 0.5f, 0, nullptr}, {"ATTACK", 0.3f, 0, nullptr},
            {"RELEASE", 0.4f, 0, nullptr}, {"MAKEUP", 0.0f, 0, nullptr}, {"MIX", 1.0f, 0, nullptr},
        }};
        t[ladder].params = {{
            {"MODE", optionValue(LadderFilter::lp24, LadderFilter::modeCount), LadderFilter::modeCount, ladderModes},
            {"CUTOFF", 0.75f, 0, nullptr},
            {"RESO", 0.2f, 0, nullptr},
            {"DRIVE", 0.0f, 0, nullptr},
            {"FEEDBACK", 0.0f, 0, nullptr},
            {"MIX", 1.0f, 0, nullptr},
        }};
        return t;
    }();
    return list;
}

}  // namespace

const TypeInfo& typeInfo(int type)
{
    return types()[static_cast<std::size_t>(std::clamp(type, 0, typeCount - 1))];
}

int optionIndex(float value, int options)
{
    return std::clamp(static_cast<int>(std::lround(value * static_cast<float>(options - 1))), 0, options - 1);
}

float optionValue(int index, int options)
{
    return options > 1 ? static_cast<float>(index) / static_cast<float>(options - 1) : 0.0f;
}

void valueText(int type, int param, float value, char* out, std::size_t size)
{
    const ParamInfo& info = typeInfo(type).params[static_cast<std::size_t>(std::clamp(param, 0, paramsPerSlot - 1))];
    if (info.options > 0) {
        std::snprintf(out, size, "%s", info.names[optionIndex(value, info.options)]);
        return;
    }
    auto hz = [&](float f) {
        if (f >= 1000.0f)
            std::snprintf(out, size, "%.1fk", static_cast<double>(f) / 1000.0);
        else
            std::snprintf(out, size, "%.0fHz", static_cast<double>(f));
    };
    auto ms = [&](float s) {
        if (s >= 1.0f)
            std::snprintf(out, size, "%.2fs", static_cast<double>(s));
        else if (s >= 0.001f)
            std::snprintf(out, size, "%.0fms", static_cast<double>(s) * 1000.0);
        else if (s > 0.0f)
            std::snprintf(out, size, "%.2fms", static_cast<double>(s) * 1000.0);
        else
            std::snprintf(out, size, "0");
    };
    if (type == eq) {
        switch (param) {
        case eqMidFreq: hz(eqMidHz(value)); return;
        case eqLowCut: if (value <= 0.001f) std::snprintf(out, size, "OFF"); else hz(eqLowCutHz(value)); return;
        case eqHighCut: if (value >= 0.999f) std::snprintf(out, size, "OFF"); else hz(eqHighCutHz(value)); return;
        default: std::snprintf(out, size, "%+.1fdB", static_cast<double>(eqGainDb(value))); return;
        }
    }
    if (type == comp) {
        switch (param) {
        case compThreshold: std::snprintf(out, size, "%.0fdB", static_cast<double>(compThresholdDb(value))); return;
        case compRatio:
            if (compSlope(value) == 0.0f) std::snprintf(out, size, "INF");
            else std::snprintf(out, size, "%.1f:1", static_cast<double>(1.0f / compSlope(value)));
            return;
        case compAttack: ms(compAttackSeconds(value)); return;
        case compRelease: ms(compReleaseSeconds(value)); return;
        case compMakeup: std::snprintf(out, size, "+%.1fdB", static_cast<double>(compMakeupDb(value))); return;
        default: break;
        }
    }
    if (type == ladder && param == ladderCutoff) {
        const float hz = cutoffHz(value);
        if (hz >= 1000.0f)
            std::snprintf(out, size, "%.1fk", static_cast<double>(hz) / 1000.0);
        else
            std::snprintf(out, size, "%.0fHz", static_cast<double>(hz));
        return;
    }
    std::snprintf(out, size, "%.0f%%", static_cast<double>(value) * 100.0);
}

// ---- LadderFilter: juce_LadderFilter.cpp/.h of JUCE 8.0.6 -------------------------------------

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

void LadderFilter::advance()
{
    cutoffTransform = cutoffSmoother.next();
    scaledResonance = resonanceSmoother.next();
}

void LadderFilter::processBlock(float* __restrict left, float* __restrict right, unsigned int frames, bool mono,
                                float feedback, float wet, float dcCoef, std::array<float, 2>& lastOut, std::array<float, 2>& dcOut)
{
    // the same arithmetic as process(), with every value the compiler would otherwise reload
    // after each store to the buffers copied into locals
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

float LadderFilter::processMono(float input)
{
    const float y = process(input, 0);
    state[1] = state[0];  // both channels stay in step, so stereo can pick up where mono left off
    return y;
}

float LadderFilter::process(float input, int channel)
{
    std::array<float, 5>& s = state[static_cast<std::size_t>(channel)];
    const float a1 = cutoffTransform;
    const float g = a1 * -1.0f + 1.0f;
    const float b0 = g * 0.76923076923f;
    const float b1 = g * 0.23076923076f;

    const float dx = gain * saturate(drive * input);
    const float a = dx + scaledResonance * -4.0f * (gain2 * saturate(drive2 * s[4]) - dx * comp);

    const float b = b1 * s[0] + a1 * s[1] + b0 * a;
    const float c = b1 * s[1] + a1 * s[2] + b0 * b;
    const float d = b1 * s[2] + a1 * s[3] + b0 * c;
    const float e = b1 * s[3] + a1 * s[4] + b0 * d;

    s[0] = a;
    s[1] = b;
    s[2] = c;
    s[3] = d;
    s[4] = e;
    return a * mix[0] + b * mix[1] + c * mix[2] + d * mix[3] + e * mix[4];
}

// ---- Equalizer --------------------------------------------------------------------------------

namespace {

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

}  // namespace

void Equalizer::configure(const std::array<float, paramsPerSlot>& v)
{
    if (v == cached)
        return;
    const float rate = sampleRate;
    auto band = [&](std::size_t i, bool on, Shape shape, float hz, float gainDb, float q) {
        const bool was = sections[i].active;
        sections[i].active = on;
        if (on)
            design(sections[i], shape, hz, gainDb, q, rate);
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

// ---- Compressor -------------------------------------------------------------------------------

float Compressor::process(float* __restrict left, float* __restrict right, unsigned int frames, const std::array<float, paramsPerSlot>& v)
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
        const float level = dbPerLog2 * fastLog2(std::max(std::fabs(l), std::fabs(r)));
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

// ---- Slot -----------------------------------------------------------------------------------

Slot::Slot()
{
    for (std::atomic<float>& p : params)
        p.store(0.0f, std::memory_order_relaxed);
}

void Slot::setSampleRate(float newRate)
{
    rate = newRate;
    filter.setSampleRate(newRate);
    equalizer.setSampleRate(newRate);
    compressor.setSampleRate(newRate);
}

void Slot::setType(int newType)
{
    type.store(std::clamp(newType, 0, typeCount - 1), std::memory_order_relaxed);
}

void Slot::setParam(int param, float value)
{
    if (param >= 0 && param < paramsPerSlot)
        params[static_cast<std::size_t>(param)].store(std::clamp(value, 0.0f, 1.0f), std::memory_order_relaxed);
}

void Slot::process(float* left, float* right, unsigned int frames)
{
    const int wanted = type.load(std::memory_order_relaxed);
    const bool started = wanted != active;
    active = wanted;
    if (active == eq || active == comp) {
        std::array<float, paramsPerSlot> values;
        for (std::size_t i = 0; i < values.size(); ++i)
            values[i] = params[i].load(std::memory_order_relaxed);
        if (active == eq) {
            if (started)
                equalizer.reset();
            equalizer.configure(values);
            equalizer.process(left, right, frames);
        } else {
            if (started)
                compressor.reset();
            gainReduction.store(compressor.process(left, right, frames, values), std::memory_order_relaxed);
        }
        return;
    }
    if (active != ladder)
        return;

    auto p = [&](int which) { return params[static_cast<std::size_t>(which)].load(std::memory_order_relaxed); };
    filter.setMode(optionIndex(p(ladderMode), LadderFilter::modeCount));
    filter.setCutoff(std::min(cutoffHz(p(ladderCutoff)), rate * 0.45f));
    filter.setResonance(p(ladderReso));
    filter.setDrive(1.0f + p(ladderDrive) * (maxDrive - 1.0f));
    if (started) {  // a freshly chosen effect starts at its settings, not on a ramp towards them
        filter.reset();
        last.fill(0.0f);
        dc.fill(0.0f);
    }
    const float feedback = p(ladderFeedback) * maxFeedback;
    const float wet = p(ladderMix);
    const float dcCoef = 1.0f - std::exp(-2.0f * pi * dcHz / rate);

    // a mono signal (every drum synth voice, mono samples) needs the filter once, not twice
    const bool mono = last[0] == last[1] && dc[0] == dc[1] && std::equal(left, left + frames, right);
    filter.processBlock(left, right, frames, mono, feedback, wet, dcCoef, last, dc);
}

}  // namespace fx
