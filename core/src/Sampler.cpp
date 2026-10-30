#include "Sampler.hpp"

#include <cmath>
#include <cstddef>
#include <utility>

/// @file Sampler.cpp
/// @brief Voice allocation and realtime mixing for the @ref Sampler.

namespace {

constexpr float attackSeconds = 0.002f;   ///< Attack ramp, long enough to avoid a click.
constexpr float releaseSeconds = 0.004f;  ///< Release ramp on noteOff or end.

}

void Sampler::setOutputSampleRate(unsigned int rate)
{
    if (rate != 0)
        outputSampleRate = rate;
}

void Sampler::setSample(int slot, Sample sample)
{
    if (slot >= 0 && slot < slotCount)
        slots[slot] = std::move(sample);
}

Sampler::Voice& Sampler::allocateVoice()
{
    for (Voice& voice : voices) {
        if (!voice.active())
            return voice;
    }
    // None free: steal the oldest (smallest age).
    Voice* oldest = &voices[0];
    for (Voice& voice : voices) {
        if (voice.age < oldest->age)
            oldest = &voice;
    }
    return *oldest;
}

void Sampler::noteOn(int slot, float velocity, float pitch, float decaySeconds)
{
    if (slot < 0 || slot >= slotCount || !slots[slot].valid() || pitch <= 0.0f)
        return;

    Voice& voice = allocateVoice();
    voice.slot = slot;
    voice.position = 0.0;
    voice.step = static_cast<double>(slots[slot].sampleRate) / outputSampleRate * pitch;
    voice.gain = velocity;
    voice.envelope = 0.0f;
    voice.envelopeStep = 1.0f / (attackSeconds * outputSampleRate);
    voice.decayEnv = 1.0f;
    voice.decayCoef = decaySeconds > 0.0f
                          ? std::exp(-1.0f / (decaySeconds * static_cast<float>(outputSampleRate)))
                          : 1.0f;
    voice.stage = Stage::attack;
    voice.age = ageCounter++;
}

void Sampler::noteOff(int slot)
{
    const float releaseStep = 1.0f / (releaseSeconds * outputSampleRate);
    for (Voice& voice : voices) {
        if (voice.active() && voice.slot == slot && voice.stage != Stage::release) {
            voice.stage = Stage::release;
            voice.envelopeStep = releaseStep;
        }
    }
}

void Sampler::render(float* output, unsigned int frameCount, unsigned int channels)
{
    for (Voice& voice : voices) {
        if (!voice.active())
            continue;

        const std::vector<float>& frames = slots[voice.slot].frames;
        for (unsigned int frame = 0; frame < frameCount; ++frame) {
            const std::size_t index = static_cast<std::size_t>(voice.position);
            if (index + 1 >= frames.size()) {   // reached the end of the sample
                voice.stage = Stage::idle;
                break;
            }

            // Linear interpolation between the two nearest source frames.
            const float frac = static_cast<float>(voice.position - static_cast<double>(index));
            const float sample = frames[index] + (frames[index + 1] - frames[index]) * frac;

            // Amplitude envelope.
            if (voice.stage == Stage::attack) {
                voice.envelope += voice.envelopeStep;
                if (voice.envelope >= 1.0f) {
                    voice.envelope = 1.0f;
                    voice.stage = Stage::playing;
                }
            } else if (voice.stage == Stage::release) {
                voice.envelope -= voice.envelopeStep;
                if (voice.envelope <= 0.0f) {
                    voice.envelope = 0.0f;
                    voice.stage = Stage::idle;
                }
            }

            const float value = sample * voice.envelope * voice.gain * voice.decayEnv;
            float* out = output + static_cast<std::size_t>(frame) * channels;
            for (unsigned int channel = 0; channel < channels; ++channel)
                out[channel] += value;

            voice.decayEnv *= voice.decayCoef;
            voice.position += voice.step;
            if (voice.decayEnv < 0.0005f)
                voice.stage = Stage::idle;  // the decay control silenced it
            if (voice.stage == Stage::idle)
                break;
        }
    }
}
