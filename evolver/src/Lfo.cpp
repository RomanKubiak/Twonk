#include "Lfo.hpp"

#include <cmath>

namespace evolver {

void Lfo::init(float fsHz) {
    fs = fsHz;
    phase = 0.0f;
    increment = 0.0f;
    held = 0.0f;
}

void Lfo::configure(const LfoPatch& patch) {
    increment = patch.rateHz / fs;
    wave = patch.wave;
}

void Lfo::retrigger() {
    phase = 0.0f;
}

float Lfo::advance(int frames) {
    const float before = phase;
    phase += increment * static_cast<float>(frames);
    const bool wrapped = phase >= 1.0f;
    while (phase >= 1.0f) phase -= 1.0f;
    (void)before;

    switch (wave) {
        case LfoWave::triangle:
            return phase < 0.5f ? phase * 4.0f - 1.0f : 3.0f - phase * 4.0f;
        case LfoWave::reverseSaw:
            return 1.0f - phase * 2.0f;
        case LfoWave::sawtooth:
            return phase * 2.0f - 1.0f;
        case LfoWave::pulse:
            return phase < 0.5f ? 1.0f : -1.0f;
        case LfoWave::random:
            if (wrapped) {
                seed = seed * 1664525u + 1013904223u;
                held = static_cast<float>(static_cast<int>(seed >> 9)) / 4194304.0f - 1.0f;
            }
            return held;
    }
    return 0.0f;
}

}  // namespace evolver
