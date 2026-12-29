#include "CowbellVoice.h"
#include "CowbellModel.h"
#include <algorithm>
#include <cmath>

namespace
{
constexpr float pi = 3.14159265358979323846f;

float polyBlep(float t, float dt)
{
    if (t < dt)
    {
        t /= dt;
        return t + t - t * t - 1.0f;
    }

    if (t > 1.0f - dt)
    {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }

    return 0.0f;
}

float pulse(float phase, float increment, float width)
{
    float value = phase < width ? 1.0f : -1.0f;
    value += polyBlep(phase, increment);

    float fallingPhase = phase - width;
    if (fallingPhase < 0.0f)
        fallingPhase += 1.0f;

    value -= polyBlep(fallingPhase, increment);
    return value;
}

void advancePhase(float& phase, float increment)
{
    phase += increment;
    if (phase >= 1.0f)
        phase -= std::floor(phase);
}

float onePoleCoeff(float frequencyHz, double sampleRate)
{
    return 1.0f - std::exp(-2.0f * pi * frequencyHz / static_cast<float>(sampleRate));
}

inline void flushTiny(float& value)
{
    if (std::fabs(value) < 1e-12f)
        value = 0.0f;
}

float semitonesFromClassicRoot(int midiNote)
{
    using namespace nb::cowbell;
    return std::clamp(static_cast<float>(midiNote - kClassicRootMidi),
                      kTransposeMinSt, kTransposeMaxSt);
}

void setBandpass(float centreHz, float q, double sampleRate,
                 float& b0, float& b2, float& a1, float& a2)
{
    const float sr = static_cast<float>(sampleRate);
    const float safeCentre = std::clamp(centreHz, 120.0f, sr * 0.42f);
    const float omega = 2.0f * pi * safeCentre / sr;
    const float sinOmega = std::sin(omega);
    const float cosOmega = std::cos(omega);
    const float alpha = sinOmega / (2.0f * std::max(q, 0.2f));
    const float a0 = 1.0f + alpha;

    b0 = alpha / a0;
    b2 = -alpha / a0;
    a1 = -2.0f * cosOmega / a0;
    a2 = (1.0f - alpha) / a0;
}

float processBiquad(float input, float& z1, float& z2,
                    float b0, float b2, float a1, float a2)
{
    const float output = b0 * input + z1;
    z1 = -a1 * output + z2;
    z2 = b2 * input - a2 * output;
    return output;
}
}

namespace nb
{
void CowbellVoice::prepare(double newSampleRate)
{
    sampleRate = nb::sanitizeSampleRate(newSampleRate);
}

void CowbellVoice::trigger(int midiNote, float velocity, ParameterValues values)
{
    const float bite = nb::clampUnit(values.bite);
    const float decay = nb::clampUnit(values.decay);
    const float tone = nb::clampUnit(values.tone);
    const float drive = nb::clampUnit(values.drive);

    const CowbellFrequencyPair frequencies = frequenciesForMidiNote(midiNote);
    const auto sr = static_cast<float>(sampleRate);
    incA = frequencies.lowerHz / sr;
    incB = frequencies.upperHz / sr;

    const float biteOffset = bite - 0.5f;
    widthA = nb::cowbell::kWidthA + nb::cowbell::kWidthBiteTrimA * biteOffset;
    widthB = nb::cowbell::kWidthB + nb::cowbell::kWidthBiteTrimB * biteOffset;

    const float decaySeconds = nb::cowbell::kDecayBaseSeconds
        + std::pow(decay, nb::cowbell::kDecayCurve) * nb::cowbell::kDecaySpanSeconds;
    const float transientSeconds = nb::cowbell::kTransientBaseSeconds
        + bite * nb::cowbell::kTransientBiteSpan;
    bodyDecay = std::exp(-1.0f / (decaySeconds * sr));
    transientDecay = std::exp(-1.0f / (transientSeconds * sr));

    lowerMix = nb::cowbell::kLowerMixBase + nb::cowbell::kLowerMixBiteTrim * bite;
    upperMix = 1.0f - lowerMix;
    interactionGain = nb::cowbell::kInteractionBase
        + nb::cowbell::kInteractionBiteGain * bite;
    transientPairGain = nb::cowbell::kTransientPairBase
        + nb::cowbell::kTransientPairBiteGain * bite;
    focusMix = nb::cowbell::kFocusBase + tone * nb::cowbell::kFocusToneSpan;
    driveGain = 1.0f + drive
        * (nb::cowbell::kDriveGain + nb::cowbell::kDriveCurve * drive * drive);
    driveLevelComp = 1.0f + nb::cowbell::kDriveLevelComp * drive;
    driveBias = nb::cowbell::kDriveBias * drive;
    driveTrim = nb::cowbell::kDriveTrim * drive;

    gritMix = std::clamp((drive - 0.45f) / 0.55f, 0.0f, 1.0f);
    gritLevels = std::exp2(12.0f - 8.0f * gritMix); // 12..4 bit
    dampCoeff = onePoleCoeff(nb::cowbell::kDampBaseHz
            + tone * nb::cowbell::kDampToneSpanHz,
        sampleRate);
    outGain = (nb::cowbell::kOutputBase + nb::cowbell::kOutputToneTrim * tone)
        * nb::cowbell::kOutputScale;

    phaseA = 0.0f;
    phaseB = nb::cowbell::kPhaseBOffset;
    env = 1.0f;
    bodyEnv = 1.0f;
    ageSeconds = 0.0f;
    velocityAmount = std::clamp(velocity, 0.0f, 1.0f);
    filterZ1 = 0.0f;
    filterZ2 = 0.0f;
    postDamp = 0.0f;
    const float centreHz = nb::cowbell::kBandCentreBaseHz
        + tone * nb::cowbell::kBandCentreToneSpanHz
        + (bite - 0.5f) * nb::cowbell::kBandCentreBiteTrimHz;
    const float q = nb::cowbell::kBandQBase
        + (1.0f - tone) * nb::cowbell::kBandQDarkAdd;
    setBandpass(centreHz, q, sampleRate, filterB0, filterB2, filterA1, filterA2);
    level = 0.0f;
    active = velocityAmount > 0.0f;
}

float CowbellVoice::renderSample()
{
    if (!active)
    {
        level = 0.0f;
        return 0.0f;
    }

    const auto sr = static_cast<float>(sampleRate);

    const float pulseA = pulse(phaseA, incA, widthA);
    const float pulseB = pulse(phaseB, incB, widthB);
    advancePhase(phaseA, incA);
    advancePhase(phaseB, incB);

    bodyEnv *= bodyDecay;
    env *= transientDecay;
    flushTiny(bodyEnv);
    flushTiny(env);

    const float bodyAmplitude = nb::cowbell::kBodyFastMix * bodyEnv
        + nb::cowbell::kBodySlowMix * std::sqrt(bodyEnv);
    const float pair = lowerMix * pulseA + upperMix * pulseB;
    const float interaction = interactionGain * pulseA * pulseB;
    const float transient = env
        * (transientPairGain * (pulseA - pulseB)
            + nb::cowbell::kTransientRingMix * pulseA * pulseB);
    const float body = bodyAmplitude * (pair + interaction);
    const float raw = velocityAmount * (body + transient);

    const float nasal = processBiquad(raw, filterZ1, filterZ2,
                                      filterB0, filterB2, filterA1, filterA2);
    flushTiny(filterZ1);
    flushTiny(filterZ2);
    const float shaped = nasal * nb::cowbell::kBandGain * focusMix + raw * (1.0f - focusMix);
    const float biased = shaped * driveGain + driveBias;
    const float saturated = (std::tanh(biased) - driveTrim) / driveLevelComp;
    float edged = saturated;
    if (gritMix > 0.0f)
    {
        const float crushed = std::round(saturated * gritLevels) / gritLevels;
        edged = saturated + (crushed - saturated) * (gritMix * 0.6f);
    }
    postDamp += dampCoeff * (edged - postDamp);
    flushTiny(postDamp);
    const float out = postDamp * outGain;

    level = std::max(std::fabs(out), level * 0.995f);
    ageSeconds += 1.0f / sr;

    if (bodyAmplitude < nb::cowbell::kSilenceThreshold || ageSeconds > nb::cowbell::kMaxAgeSeconds)
        active = false;

    return out;
}

CowbellFrequencyPair CowbellVoice::frequenciesForMidiNote(int midiNote)
{
    const float transpose = std::pow(2.0f, semitonesFromClassicRoot(midiNote) / 12.0f);
    const float lower = nb::cowbell::kClassicLowerHz * transpose;
    return { lower, lower * nb::cowbell::kClassicRatio };
}
}
