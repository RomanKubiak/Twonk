/// @file
/// @brief Gated ADSR / AR envelope generator.
#pragma once

#include "Patch.hpp"

namespace odyssey {

/// @brief Envelope stage.
enum class EnvStage { idle, attack, decay, sustain, release };

/// @brief A gated envelope. An instance runs in one mode: call @ref adsr or
/// @ref ar once per sample. Gate it on a note-on (or MIDI retrigger) and off on
/// note-off.
class Env {
public:
    /// @brief Prepare for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Open (true) or close (false) the gate.
    /// @param on true to start the attack, false to start the release.
    void gate(bool on);

    /// @brief Advance one sample as an ADSR envelope.
    /// @param p ADSR times/level.
    /// @return the new level, 0..1.
    float adsr(const AdsrPatch& p);

    /// @brief Advance one sample as an AR gate generator (holds at peak).
    /// @param p AR times.
    /// @return the new level, 0..1.
    float ar(const ArPatch& p);

    /// @brief Current stage (used to release a voice once it idles).
    /// @return the stage.
    EnvStage stage() const { return stageValue; }

private:
    float level = 0.0f;         ///< current output 0..1
    EnvStage stageValue = EnvStage::idle;
    float fs = 48000.0f;        ///< sample rate
};

}  // namespace odyssey
