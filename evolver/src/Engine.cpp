#include "Engine.hpp"

namespace evolver {

namespace {

/// Headroom for the summed voices.
///
/// Learned on the other synth in this repository rather than here: a bus that
/// is hard clamped turns every level control above the clipping point into a
/// switch, because clamping a signal already over the rail returns the same
/// rail however much gain preceded it. Voices are summed, so the sum runs hot
/// long before any one voice does.
constexpr float outputTrim = 0.5f;

/// Transparent below the knee, asymptotic to one above it.
constexpr float limitKnee = 0.75f;

/// @brief Round off anything past @ref limitKnee instead of clipping it.
/// @param x the sample.
/// @return the limited sample.
float softLimit(float x) {
    const float magnitude = x < 0.0f ? -x : x;
    if (magnitude <= limitKnee) return x;
    const float over = (magnitude - limitKnee) / (1.0f - limitKnee);
    const float shaped = limitKnee + (1.0f - limitKnee) * (over / (1.0f + over));
    return x < 0.0f ? -shaped : shaped;
}

}  // namespace

void Engine::init(float fsHz) {
    fs = fsHz;
    bank.initPlaceholders();
    ppg.initPlaceholders();
    for (Voice& v : voices) v.init(fs, &bank, &ppg);
    chain.configure(1, voiceCount);     // one hardware Evolver upstream
}

void Engine::setVoiceMemory(int index, float* loopLeft, float* loopRight, int loopFrames,
                            float* delayBuffer, std::size_t delayFrames) {
    if (index < 0 || index >= voiceCount) return;
    voices[index].setMemory(loopLeft, loopRight, loopFrames, delayBuffer, delayFrames);
}

void Engine::setExternalInput(const float* left, const float* right) {
    externalLeft = left;
    externalRight = right;
}

void Engine::noteOn(std::uint8_t note, std::uint8_t velocity) {
    if (velocity == 0) { noteOff(note); return; }
    const int at = chain.assign(note, velocity);
    if (at >= 0 && at < voiceCount) voices[at].noteOn(note, velocity);
}

void Engine::noteOff(std::uint8_t note) {
    const int at = chain.release(note);
    if (at >= 0 && at < voiceCount) voices[at].noteOff(note);
}

void Engine::allNotesOff() {
    for (Voice& v : voices) v.noteOff(v.note());
    chain.reset();
}

Voice& Engine::voice(int index) {
    return voices[index >= 0 && index < voiceCount ? index : 0];
}

int Engine::activeVoices() const {
    int count = 0;
    for (const Voice& v : voices) if (v.active()) count++;
    return count;
}

void Engine::renderBlock(float* left, float* right) {
    for (int n = 0; n < audioBlock; n++) left[n] = right[n] = 0.0f;

    const bool processingInput = externalLeft != nullptr;
    for (Voice& v : voices) {
        if (!v.active() && !processingInput) continue;
        v.renderBlock(mixLeft, mixRight, externalLeft, externalRight, audioBlock);
        for (int n = 0; n < audioBlock; n++) {
            left[n] += mixLeft[n];
            right[n] += mixRight[n];
        }
    }

    for (int n = 0; n < audioBlock; n++) {
        left[n] = clampUnit(softLimit(left[n] * masterLevel * outputTrim));
        right[n] = clampUnit(softLimit(right[n] * masterLevel * outputTrim));
    }
}

}  // namespace evolver
