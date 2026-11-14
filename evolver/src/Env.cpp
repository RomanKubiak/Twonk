#include "Env.hpp"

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
    stage = Stage::idle;
    level = 0.0f;
    waited = 0.0f;
}

void Env::configure(const EnvPatch& patch) {
    delaySamples = patch.delay * fs;
    attackRate = rateFor(patch.attack, fs);
    decayRate = rateFor(patch.decay, fs);
    releaseRate = rateFor(patch.release, fs);
    sustainLevel = patch.sustain;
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
            level -= decayRate;
            if (level <= sustainLevel) { level = sustainLevel; stage = Stage::sustain; }
            break;
        case Stage::sustain:
            level = sustainLevel;
            break;
        case Stage::release:
            level -= releaseRate;
            if (level <= 0.0f) { level = 0.0f; stage = Stage::idle; }
            break;
    }
    return level * scale;
}

}  // namespace evolver
