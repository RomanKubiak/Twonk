#include "CowbellEngine.h"
#include "CowbellModel.h"
#include <algorithm>
#include <cmath>

namespace nb
{
namespace
{
float clipGuard(float value, bool& clipped)
{
    if (value > 0.98f)
    {
        clipped = true;
        return 0.98f;
    }

    if (value < -0.98f)
    {
        clipped = true;
        return -0.98f;
    }

    return value;
}

float trimGain(float gain)
{
    if (!std::isfinite(gain))
        gain = 0.72f;

    const float g = std::clamp(gain, 0.0f, 1.0f);
    return 0.08f + g * 0.92f;
}

float hotAmount(float gain)
{
    const float g = std::clamp(gain, 0.0f, 1.0f);
    const float hot = std::clamp((g - nb::cowbell::kGainHotKnee) / (1.0f - nb::cowbell::kGainHotKnee),
                                 0.0f, 1.0f);
    return hot * hot * (3.0f - 2.0f * hot);
}
}

void CowbellEngine::prepare(double sampleRate)
{
    currentSampleRate = nb::sanitizeSampleRate(sampleRate);
    for (auto& voice : voices)
        voice.prepare(currentSampleRate);
    meterL.store(0.0f, std::memory_order_relaxed);
    meterR.store(0.0f, std::memory_order_relaxed);
    clipFlag.store(false, std::memory_order_relaxed);
    peakHold = 0.0f;
    holdTime = 0.0f;
}

void CowbellEngine::setParameters(ParameterValues values)
{
    params.bite = clampUnit(values.bite);
    params.decay = clampUnit(values.decay);
    params.tone = clampUnit(values.tone);
    params.drive = clampUnit(values.drive);
    params.gain = clampUnit(values.gain);
}

void CowbellEngine::noteOn(int midiNote, float velocity)
{
    auto* target = &voices.front();
    for (auto& voice : voices)
    {
        if (!voice.isActive())
        {
            target = &voice;
            break;
        }

        if (voice.currentLevel() < target->currentLevel())
            target = &voice;
    }

    target->trigger(midiNote, velocity, params);
}

void CowbellEngine::render(float* left, float* right, int numSamples)
{
    if (left == nullptr || right == nullptr || numSamples <= 0)
        return;

    const float trim = trimGain(params.gain);
    const float hot = hotAmount(params.gain);
    const float wet = nb::cowbell::kGainWetMax * hot;
    const float satPre = 1.0f + nb::cowbell::kGainSatDrive * hot;
    const float loud = 1.0f + nb::cowbell::kGainHotBoost * hot;
    float peak = 0.0f;
    bool blockClipped = false;
    float prePeak = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        float sample = 0.0f;
        for (auto& voice : voices)
            sample += voice.renderSample();

        const float pre = sample * trim;
        prePeak = std::max(prePeak, std::fabs(pre));
        float mixed = pre;
        if (wet > 0.0f)
        {
            const float sat = std::tanh(pre * satPre) * nb::cowbell::kGainSatMakeup;
            mixed = pre * (1.0f - wet) + sat * wet;
        }
        const float protectedSample = clipGuard(mixed * loud, blockClipped);
        left[i] = protectedSample;
        right[i] = protectedSample;
        peak = std::max(peak, std::fabs(protectedSample));
    }

    if (hot > 0.02f && prePeak > nb::cowbell::kGainClipTrip)
        blockClipped = true;

    const float dt = static_cast<float>(numSamples) / static_cast<float>(currentSampleRate);
    const float fall = std::exp(-dt / 0.30f);
    if (peak >= peakHold)
    {
        peakHold = peak;
        holdTime = 0.12f;
    }
    else if (holdTime > 0.0f)
    {
        holdTime -= dt;
    }
    else
    {
        peakHold *= fall;
    }
    meterL.store(peakHold, std::memory_order_relaxed);
    meterR.store(peakHold, std::memory_order_relaxed);

    if (blockClipped)
        clipFlag.store(true, std::memory_order_relaxed);
}
}
