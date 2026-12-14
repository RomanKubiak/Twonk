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
    phase = wrapUnit(phase);
    (void)before;

    // the triangle swings both ways; the saws, the square and random run from 0 up to twice its
    // peak, the same span all above the destination's setting (on the unit a square at amount 30
    // on pitch steps between the note and +14.7 semitones, a triangle +-7: tools/compare
    // lfo_sync_pitch, runs 51 - 52)
    switch (wave) {
        case LfoWave::triangle:
            return phase < 0.5f ? phase * 4.0f - 1.0f : 3.0f - phase * 4.0f;
        case LfoWave::reverseSaw:
            return 2.0f - phase * 2.0f;
        case LfoWave::sawtooth:
            return phase * 2.0f;
        case LfoWave::pulse:
            return phase < 0.5f ? 0.0f : 2.0f;   // low first: key synced, the unit starts a note in the low half (highpass_lfo, run 66)
        case LfoWave::random:
            if (wrapped) {
                seed = seed * 1664525u + 1013904223u;
                held = static_cast<float>(static_cast<int>(seed >> 9)) / 4194304.0f - 1.0f;
            }
            return held + 1.0f;
    }
    return 0.0f;
}

}  // namespace evolver
