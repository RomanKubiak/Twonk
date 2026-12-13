#include "Env.hpp"

#include "Fast.hpp"

namespace odyssey {

namespace {

/// @brief Per-sample one-pole rate for a given time-to-~63%.
float rateFor(float seconds, float fs) {
    if (seconds < 1e-4f) seconds = 1e-4f;
    return 1.0f - fast::exp(-1.0f / (seconds * fs));
}

}  // namespace

void Env::init(float fsHz) {
    level = 0.0f;
    stageValue = EnvStage::idle;
    fs = fsHz;
    configure(AdsrPatch{});
}

void Env::gate(bool on) {
    stageValue = on ? EnvStage::attack : EnvStage::release;
}

void Env::configure(const AdsrPatch& p) {
    attackRate = rateFor(p.attack, fs);
    decayRate = rateFor(p.decay, fs);
    releaseRate = rateFor(p.release, fs);
    sustainLevel = p.sustain;
}

void Env::configure(const ArPatch& p) {
    attackRate = rateFor(p.attack, fs);
    decayRate = 1.0f;           // no decay stage: it holds at the peak while gated
    releaseRate = rateFor(p.release, fs);
    sustainLevel = 1.0f;
}

float Env::tick() {
    switch (stageValue) {
        case EnvStage::attack:
            level += attackRate * (1.02f - level);      // aim past 1 so it arrives
            if (level >= 1.0f) { level = 1.0f; stageValue = EnvStage::decay; }
            break;
        case EnvStage::decay:
            level += decayRate * (sustainLevel - level);
            if (level <= sustainLevel + 1e-3f) stageValue = EnvStage::sustain;
            break;
        case EnvStage::sustain:
            level = sustainLevel;
            break;
        case EnvStage::release:
            level -= releaseRate * level;
            if (level <= 1e-4f) { level = 0.0f; stageValue = EnvStage::idle; }
            break;
        case EnvStage::idle:
            level = 0.0f;
            break;
    }
    return level;
}

float Env::advance(int samples) {
    for (int i = 0; i < samples; i++) tick();
    return level;
}

}  // namespace odyssey
