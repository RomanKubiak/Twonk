/// @file
/// @brief LFO + sample & hold, with optional lock to the MIDI clock.
#pragma once

#include "Patch.hpp"

namespace odyssey {

/// @brief Low-frequency oscillator with a built-in sample & hold.
///
/// When a patch sets the LFO to @ref LfoSync::midi the phase is driven from the
/// shared MIDI-clock phase instead of free-running, so every synced voice stays
/// locked to the sequencer.
class Lfo {
public:
    /// @brief Prepare for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Advance a free-running LFO by @p samples and evaluate it.
    /// @param rateHz LFO rate.
    /// @param samples samples to advance (one control block).
    /// @param wave LFO waveform.
    /// @return a value in [-1, 1].
    float advance(float rateHz, int samples, LfoWave wave);

    /// @brief MIDI-synced LFO driven by the shared clock phase.
    /// @param clockPhase phase over the chosen division (fractional part used).
    /// @param wave LFO waveform.
    /// @return a value in [-1, 1].
    float advanceSynced(float clockPhase, LfoWave wave);

    /// @brief Sample & hold: latch @p source on a clock edge.
    /// @param source value to sample.
    /// @param clockEdge true on the sampling edge.
    /// @param lagCoef one-pole coefficient for OUTPUT LAG; 1 holds the step, less
    ///        slews towards it.
    /// @return the held value, after the lag.
    float sampleHold(float source, bool clockEdge, float lagCoef = 1.0f);

    /// @brief Current phase (used to detect S&H edges on LFO wrap).
    float phase() const { return phaseValue; }
    /// @brief Phase on the previous sample.
    float prevPhase() const { return prevPhaseValue; }

private:
    float laggedValue = 0.0f;   ///< the held value after OUTPUT LAG
    float phaseValue = 0.0f;
    float prevPhaseValue = 0.0f;
    float fs = 48000.0f;
    float shValue = 0.0f;       ///< current sample & hold output
};

}  // namespace odyssey
