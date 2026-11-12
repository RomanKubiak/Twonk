#include "Env.hpp"

#include "Fast.hpp"

#include <cmath>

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
}

void Env::gate(bool on) {
    stageValue = on ? EnvStage::attack : EnvStage::release;
}

float Env::adsr(const AdsrPatch& p) {
    switch (stageValue) {
        case EnvStage::attack:
            level += rateFor(p.attack, fs) * (1.02f - level);
            if (level >= 1.0f) { level = 1.0f; stageValue = EnvStage::decay; }
            break;
        case EnvStage::decay:
            level += rateFor(p.decay, fs) * (p.sustain - level);
            if (level <= p.sustain + 1e-3f) stageValue = EnvStage::sustain;
            break;
        case EnvStage::sustain:
            level = p.sustain;
            break;
        case EnvStage::release:
            level += rateFor(p.release, fs) * (0.0f - level);
            if (level <= 1e-4f) { level = 0.0f; stageValue = EnvStage::idle; }
            break;
        case EnvStage::idle:
            level = 0.0f;
            break;
    }
    return level;
}

float Env::ar(const ArPatch& p) {
    switch (stageValue) {
        case EnvStage::attack:
            level += rateFor(p.attack, fs) * (1.02f - level);
            if (level >= 1.0f) { level = 1.0f; stageValue = EnvStage::sustain; }
            break;
        case EnvStage::decay:       // hold at peak while gated
        case EnvStage::sustain:
            level = 1.0f;
            break;
        case EnvStage::release:
            level += rateFor(p.release, fs) * (0.0f - level);
            if (level <= 1e-4f) { level = 0.0f; stageValue = EnvStage::idle; }
            break;
        case EnvStage::idle:
            level = 0.0f;
            break;
    }
    return level;
}

}  // namespace odyssey
