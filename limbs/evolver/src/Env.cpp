#include "Env.hpp"

#include <cmath>

namespace evolver {

namespace {

/// @brief Per-sample step that crosses a unit span in @p seconds.
float rateFor(float seconds, float fs) {
    const float samples = seconds * fs;
    return samples > 1.0f ? 1.0f / samples : 1.0f;
}

}  // namespace

void Env::init(float fsHz) {
    fs = fsHz;
    configured = false;
    stage = Stage::idle;
    level = 0.0f;
    waited = 0.0f;
}

void Env::configure(const EnvPatch& patch) {
    // called every control block (the time destinations): the rates only when something moved
    if (configured && patch.delay == last.delay && patch.attack == last.attack && patch.decay == last.decay
        && patch.sustain == last.sustain && patch.release == last.release && patch.linear == last.linear)
        return;
    configured = true;
    last = patch;
    delaySamples = patch.delay * fs;
    attackRate = rateFor(patch.attack, fs);
    // decay and release fall exponentially, as the hardware's do: a share of what is left each
    // sample, set by their time constants
    decayRate = patch.decay * fs > 1.0f ? 1.0f - std::exp(-1.0f / (patch.decay * fs)) : 1.0f;
    releaseRate = patch.release * fs > 1.0f ? 1.0f - std::exp(-1.0f / (patch.release * fs)) : 1.0f;
    sustainLevel = patch.sustain;
    // linear (Exp/Lin Env): straight lines taking the time the curve takes to fall 20 dB
    linear = patch.linear;
    decayStep = patch.decay * fs * 2.3f > 1.0f ? 1.0f / (patch.decay * fs * 2.3f) : 1.0f;
    releaseStep = patch.release * fs * 2.3f > 1.0f ? 1.0f / (patch.release * fs * 2.3f) : 1.0f;
}

void Env::gateOn(float velocity) {
    scale = 1.0f;
    (void)velocity;     // velocity scaling arrives with the mod matrix
    stage = delaySamples > 0.0f ? Stage::delay : Stage::attack;
    waited = 0.0f;
}

void Env::gateOff() {
    if (stage != Stage::idle) stage = Stage::release;
}

float Env::tick() {
    switch (stage) {
        case Stage::idle:
            return 0.0f;
        case Stage::delay:
            waited += 1.0f;
            if (waited >= delaySamples) stage = Stage::attack;
            return 0.0f;
        case Stage::attack:
            level += attackRate;
            if (level >= 1.0f) { level = 1.0f; stage = Stage::decay; }
            break;
        case Stage::decay:
            if (linear) level -= decayStep;
            else level += (sustainLevel - level) * decayRate;
            if (level - sustainLevel < 1e-4f) { level = sustainLevel; stage = Stage::sustain; }
            break;
        case Stage::sustain:
            level = sustainLevel;
            break;
        case Stage::release:
            level -= linear ? releaseStep : level * releaseRate;
            if (level < 1e-4f) { level = 0.0f; stage = Stage::idle; }   // -80 dB
            break;
    }
    return level * scale;
}

}  // namespace evolver
