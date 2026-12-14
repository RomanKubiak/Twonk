/// @file
/// @brief PPG-style wavetables, as an alternative to the Evolver's VS waves.
#pragma once

#include <cstdint>

namespace evolver {

/// Waves in one PPG-style table.
inline constexpr int ppgWavesPerTable = 64;
/// Samples in one wave.
inline constexpr int ppgWaveLength = 128;
/// Tables the bank holds.
///
/// Eight, which is 64 KB of 8-bit waves and fits beside everything else in the
/// Teensy's own memory. A PPG carried about thirty; raising this is the first
/// thing PSRAM buys, and nothing but the constant has to change.
inline constexpr int ppgTableCount = 8;

/// @brief A bank of wavetables swept by position rather than selected by index.
///
/// This is the difference worth keeping between the two digital oscillator
/// modes, and the reason both are here. The Evolver's digital oscillators pick
/// one of 128 fixed Prophet VS waveshapes and then modulate around it. A PPG
/// scans a position through a table of waves, so the timbre moves continuously
/// as the position is swept - the sweep is the instrument, not a modulation of
/// it. Running the sweep as an oscillator parameter in its own right is what
/// makes it sound like a PPG rather than like an Evolver with a wavetable in
/// it.
///
/// The real PPG tables are 8-bit ROM contents that are not ours to ship, so the
/// bank starts on a generated set and takes real data through @ref loadWave.
/// Samples are kept as int8 because that is the width the machines used, so
/// nothing is lost by it.
class PpgTable {
public:
    /// @brief Fill every table with a generated sweep.
    ///
    /// Each table sweeps from something close to a sine at position 0 towards a
    /// progressively brighter harmonic spectrum, which gives the position
    /// control an audible job before any real data is loaded.
    /// @note Call once at start-up; it writes the whole bank.
    void initPlaceholders();

    /// @brief Replace one wave of one table.
    /// @param table which table, 0 - 31.
    /// @param wave which wave within it, 0 - 63.
    /// @param samples @ref ppgWaveLength samples in [-1, 1].
    void loadWave(int table, int wave, const float* samples);

    /// @brief Read the bank at a position and phase, interpolating both ways.
    /// @param table which table, 0 - 31.
    /// @param position 0..1 across the table's waves.
    /// @param phase 0..1 within the wave.
    /// @return a sample in [-1, 1].
    /// @note Interpolating between adjacent waves is the later PPG behaviour;
    ///       the earlier machines stepped between them, which is coarser and
    ///       part of their sound. @ref sampleStepped is that version.
    float sample(int table, float position, float phase) const;

    /// @brief Read the bank without interpolating between waves.
    /// @param table which table, 0 - 31.
    /// @param position 0..1 across the table's waves.
    /// @param phase 0..1 within the wave.
    /// @return a sample in [-1, 1].
    float sampleStepped(int table, float position, float phase) const;

private:
    /// @brief One wave's samples, with both indices clamped.
    /// @param table which table.
    /// @param wave which wave.
    /// @return a pointer to @ref ppgWaveLength 8-bit samples.
    const std::int8_t* waveAt(int table, int wave) const;

    std::int8_t waves[ppgTableCount][ppgWavesPerTable][ppgWaveLength] = {};
};

}  // namespace evolver
