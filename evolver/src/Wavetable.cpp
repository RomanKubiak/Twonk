#include "Wavetable.hpp"

#include "Config.hpp"
#include "RomWaveshapes.hpp"

#include <cmath>

namespace evolver {

void WaveBank::initPlaceholders() {
    for (int w = 0; w < waveshapeCount; w++) {
        const int harmonics = 1 + w % 16;
        for (int i = 0; i < waveshapeLength; i++) {
            const float turns = static_cast<float>(i) / static_cast<float>(waveshapeLength);
            float sum = 0.0f;
            float norm = 0.0f;
            for (int h = 1; h <= harmonics; h++) {
                const float gain = 1.0f / static_cast<float>(h);
                sum += gain * std::sin(6.2831853f * turns * static_cast<float>(h));
                norm += gain;
            }
            const float value = norm > 0.0f ? sum / norm : 0.0f;
            tables[w][i] = static_cast<std::int16_t>(value * 32767.0f);
        }
    }
    // the shapes dumped from the hardware, where there are any, over the placeholders
    for (int w = 0; w < waveshapeCount && w < romWaveshapeCount; w++)
        if (romWaveshapePresent[w]) load(w, romWaveshapes[w]);
}

void WaveBank::load(int index, const std::int16_t* words) {
    if (index < 0 || index >= waveshapeCount || words == nullptr) return;
    for (int i = 0; i < waveshapeLength; i++) tables[index][i] = words[i];
}

float WaveBank::sample(int index, float phase) const {
    const int at = index < 0 ? 0 : (index >= waveshapeCount ? waveshapeCount - 1 : index);
    const float position = phase * static_cast<float>(waveshapeLength);
    const int i = static_cast<int>(position);
    const float frac = position - static_cast<float>(i);
    const int first = i < 0 ? 0 : (i >= waveshapeLength ? waveshapeLength - 1 : i);
    const int next = first + 1 >= waveshapeLength ? 0 : first + 1;
    const float a = static_cast<float>(tables[at][first]) / 32768.0f;
    const float b = static_cast<float>(tables[at][next]) / 32768.0f;
    return a + frac * (b - a);
}

void DigitalOsc::init(float fsHz) {
    fs = fsHz;
    phase = 0.0f;
}

float DigitalOsc::advance(float increment) {
    phase += increment;
    phase = wrapUnit(phase);
    return phase;
}

}  // namespace evolver
