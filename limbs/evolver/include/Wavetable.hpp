/// @file
/// @brief The digital oscillator pair (1 and 2) and the waveshape bank.
#pragma once

#include <cstdint>

namespace evolver {

/// Waveshapes the hardware holds.
inline constexpr int waveshapeCount = 128;
/// Samples in one waveshape, as a waveshape dump carries them.
inline constexpr int waveshapeLength = 128;

/// @brief The 128 waveshapes the digital oscillators read.
///
/// The hardware's own shapes are Prophet VS waves in ROM, which are not ours to
/// ship: the right way to fill this is to ask the attached Evolver for them,
/// one waveshape dump at a time, and keep what comes back. Until that happens
/// the bank holds a plain harmonic series so the engine makes sound and the
/// shape parameter does something audible.
///
/// Samples are kept as int16 because that is what they are - the ROM shapes
/// are 12-bit two's complement, the user shapes 96 - 127 a full 16 bits - and
/// because 128 shapes of 128 floats would be a quarter of the Teensy's memory
/// for no gain.
class WaveBank {
public:
    /// @brief Fill the bank with the placeholder series, then lay the shapes dumped from the
    ///        hardware (RomWaveshapes.hpp) over it, where there are any.
    /// @note Call once at start-up; it writes every table.
    void initPlaceholders();

    /// @brief Replace one waveshape with data from the hardware.
    /// @param index which waveshape, 0 - 127.
    /// @param words @ref waveshapeLength samples, as a dump carries them.
    void load(int index, const std::int16_t* words);

    /// @brief Read one waveshape.
    /// @param index which waveshape, 0 - 127.
    /// @param phase 0..1 within the shape.
    /// @return a sample in [-1, 1].
    float sample(int index, float phase) const;

private:
    std::int16_t tables[waveshapeCount][waveshapeLength] = {};
};

/// @brief One digital oscillator's phase.
///
/// The oscillator holds nothing but its phase, because what it reads differs
/// per mode: a fixed VS waveshape, or a position swept through a PPG table.
/// Keeping the phase here means switching modes does not jump the waveform.
class DigitalOsc {
public:
    /// @brief Prepare the oscillator for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Advance the phase by one sample.
    /// @param increment phase increment per sample, in turns.
    /// @return the new phase, 0..1.
    float advance(float increment);

    /// @brief Reset the phase, for hard sync and note starts.
    void reset() { phase = 0.0f; }

private:
    float fs = 44100.0f;
    float phase = 0.0f;         ///< 0..1
};

}  // namespace evolver
