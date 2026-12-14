#include "PpgTable.hpp"

#include <cmath>

namespace evolver {

namespace {

/// @brief Read @p wave at @p phase with linear interpolation between samples.
float readWave(const std::int8_t* wave, float phase) {
    const float position = phase * static_cast<float>(ppgWaveLength);
    const int i = static_cast<int>(position);
    const float frac = position - static_cast<float>(i);
    const int at = i < 0 ? 0 : (i >= ppgWaveLength ? ppgWaveLength - 1 : i);
    const int next = at + 1 >= ppgWaveLength ? 0 : at + 1;
    const float a = static_cast<float>(wave[at]) / 128.0f;
    const float b = static_cast<float>(wave[next]) / 128.0f;
    return a + frac * (b - a);
}

int clampIndex(int value, int limit) {
    return value < 0 ? 0 : (value >= limit ? limit - 1 : value);
}

}  // namespace

void PpgTable::initPlaceholders() {
    for (int t = 0; t < ppgTableCount; t++) {
        for (int w = 0; w < ppgWavesPerTable; w++) {
            // Position opens the spectrum up: one harmonic at the bottom of the
            // table, the whole series by the top, with the table index tilting
            // how fast that happens.
            const float openness = static_cast<float>(w) / static_cast<float>(ppgWavesPerTable - 1);
            const float tilt = 1.0f + static_cast<float>(t % 8) * 0.35f;
            const int harmonics = 1 + static_cast<int>(openness * tilt * 15.0f);
            for (int i = 0; i < ppgWaveLength; i++) {
                const float turns = static_cast<float>(i) / static_cast<float>(ppgWaveLength);
                float sum = 0.0f;
                float norm = 0.0f;
                for (int h = 1; h <= harmonics; h++) {
                    const float gain = 1.0f / static_cast<float>(h);
                    sum += gain * std::sin(6.2831853f * turns * static_cast<float>(h));
                    norm += gain;
                }
                const float value = norm > 0.0f ? sum / norm : 0.0f;
                waves[t][w][i] = static_cast<std::int8_t>(value * 127.0f);
            }
        }
    }
}

void PpgTable::loadWave(int table, int wave, const float* samples) {
    if (samples == nullptr) return;
    if (table < 0 || table >= ppgTableCount) return;
    if (wave < 0 || wave >= ppgWavesPerTable) return;
    for (int i = 0; i < ppgWaveLength; i++)
        waves[table][wave][i] = static_cast<std::int8_t>(samples[i] * 127.0f);
}

const std::int8_t* PpgTable::waveAt(int table, int wave) const {
    return waves[clampIndex(table, ppgTableCount)][clampIndex(wave, ppgWavesPerTable)];
}

float PpgTable::sample(int table, float position, float phase) const {
    const float across = position * static_cast<float>(ppgWavesPerTable - 1);
    const int w = static_cast<int>(across);
    const float blend = across - static_cast<float>(w);
    const float a = readWave(waveAt(table, w), phase);
    const float b = readWave(waveAt(table, w + 1), phase);
    return a + blend * (b - a);
}

float PpgTable::sampleStepped(int table, float position, float phase) const {
    const int w = static_cast<int>(position * static_cast<float>(ppgWavesPerTable - 1) + 0.5f);
    return readWave(waveAt(table, w), phase);
}

}  // namespace evolver
