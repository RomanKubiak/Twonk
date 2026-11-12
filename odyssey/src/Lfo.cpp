#include "Lfo.hpp"

#include "Fast.hpp"

#include <cmath>

namespace odyssey {

namespace {


/// @brief Evaluate an LFO waveform at @p phase.
float shape(float phase, LfoWave wave) {
    switch (wave) {
        case LfoWave::tri:    return 4.0f * std::fabs(phase - 0.5f) - 1.0f;
        case LfoWave::square: return phase < 0.5f ? 1.0f : -1.0f;
        case LfoWave::saw:    return 2.0f * phase - 1.0f;
        case LfoWave::sampleHold: return 0.0f;      // handled by Lfo::sampleHold
        case LfoWave::sine:   break;
    }
    return fast::sinTurns(phase);
}

}  // namespace

void Lfo::init(float fsHz) {
    phaseValue = 0.0f;
    prevPhaseValue = 0.0f;
    fs = fsHz;
    shValue = 0.0f;
}

float Lfo::advance(float rateHz, int samples, LfoWave wave) {
    prevPhaseValue = phaseValue;
    phaseValue += rateHz * static_cast<float>(samples) / fs;
    phaseValue = fast::wrap01(phaseValue);
    return shape(phaseValue, wave);
}

float Lfo::advanceSynced(float clockPhase, LfoWave wave) {
    prevPhaseValue = phaseValue;
    phaseValue = fast::wrap01(clockPhase);
    return shape(phaseValue, wave);
}

float Lfo::sampleHold(float source, bool clockEdge) {
    if (clockEdge) shValue = source;
    return shValue;
}

}  // namespace odyssey
