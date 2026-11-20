#include "Engine.hpp"

#include "Program.hpp"
#include "ProgramSpec.hpp"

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
    // Everything to the master and nowhere else, until something says otherwise.
    for (int v = 0; v < voiceCount; v++) { voicePair[v] = -1; voiceToMaster[v] = 1.0f; }
    initProgram();
}

void Engine::setProgramParam(int number, int value) {
    if (number < 0 || number >= spec::paramCount) return;
    const spec::Param& info = spec::params[number];
    const int v = value < info.min ? info.min : (value > info.max ? info.max : value);
    programBytes[number] = static_cast<std::uint8_t>(v);
    for (Voice& voice : voices) applyProgramParam(voice.patch(), number, v);
}

void Engine::setSequenceStep(int step, int value) {
    if (step >= 0 && step < 64) programBytes[spec::paramCount + step] = static_cast<std::uint8_t>(value);
}

void Engine::loadProgram(const std::uint8_t* bytes) {
    for (int n = 0; n < spec::paramCount; n++) setProgramParam(n, bytes[n]);
    for (int s = 0; s < 64; s++) setSequenceStep(s, bytes[spec::paramCount + s]);
}

void Engine::initProgram() {
    for (int n = 0; n < spec::paramCount; n++) setProgramParam(n, spec::params[n].def);
    for (int s = 0; s < 64; s++) setSequenceStep(s, 0);
}

void Engine::setVoiceMemory(int index, float* loopLeft, float* loopRight, int loopFrames,
                            float* delayBuffer, std::size_t delayFrames) {
    if (index < 0 || index >= voiceCount) return;
    voices[index].setMemory(loopLeft, loopRight, loopFrames, delayBuffer, delayFrames);
}

void Engine::routeVoice(int index, int pair, float toMaster) {
    if (index < 0 || index >= voiceCount) return;
    voicePair[index] = pair;
    voiceToMaster[index] = toMaster < 0.0f ? 0.0f : (toMaster > 1.0f ? 1.0f : toMaster);
}

void Engine::renderChannels(float* const* channels) {
    for (int c = 0; c < outputChannels; c++)
        if (channels[c] != nullptr)
            for (int n = 0; n < audioBlock; n++) channels[c][n] = 0.0f;

    const bool processingInput = externalLeft != nullptr;
    for (int v = 0; v < voiceCount; v++) {
        Voice& voice = voices[v];
        if (!voice.active() && !processingInput) continue;
        voice.renderBlock(mixLeft, mixRight, externalLeft, externalRight, audioBlock);

        // Its own pair takes it whole; the master takes as much as it is sent.
        const int pair = voicePair[v];
        if (pair >= 0 && pair < outputPairs && pair != masterPair) {
            float* l = channels[pair * 2];
            float* r = channels[pair * 2 + 1];
            for (int n = 0; n < audioBlock; n++) {
                if (l != nullptr) l[n] += mixLeft[n];
                if (r != nullptr) r[n] += mixRight[n];
            }
        }
        const float send = voiceToMaster[v];
        if (send > 0.0f && masterPair >= 0 && masterPair < outputPairs) {
            float* l = channels[masterPair * 2];
            float* r = channels[masterPair * 2 + 1];
            for (int n = 0; n < audioBlock; n++) {
                if (l != nullptr) l[n] += mixLeft[n] * send;
                if (r != nullptr) r[n] += mixRight[n] * send;
            }
        }
    }

    for (int c = 0; c < outputChannels; c++) {
        if (channels[c] == nullptr) continue;
        for (int n = 0; n < audioBlock; n++)
            channels[c][n] = clampUnit(softLimit(channels[c][n] * masterLevel * outputTrim));
    }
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
