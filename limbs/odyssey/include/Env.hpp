/// @file
/// @brief Gated ADSR / AR envelope generator.
#pragma once

#include "Patch.hpp"

namespace odyssey {

/// @brief Envelope stage.
enum class EnvStage { idle, attack, decay, sustain, release };

/// @brief A gated envelope, ADSR or AR.
///
/// @ref configure turns the patch's times into per-sample rates and is called
/// at the control rate; @ref tick then costs a multiply and an add. An AR gate
/// is an ADSR that sustains at 1. Gate it on a note-on (or MIDI retrigger) and
/// off on note-off.
class Env {
public:
    /// @brief Prepare for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Open (true) or close (false) the gate.
    /// @param on true to start the attack, false to start the release.
    void gate(bool on);

    /// @brief Work out the per-sample rates for an ADSR patch. Control rate.
    /// @param p ADSR times/level.
    void configure(const AdsrPatch& p);

    /// @brief Work out the per-sample rates for an AR patch (sustains at 1).
    /// @param p AR times.
    void configure(const ArPatch& p);

    /// @brief Advance one sample. Audio rate.
    /// @return the new level, 0..1.
    float tick();

    /// @brief Advance @p samples at once (for an envelope only used as a
    ///        modulation source, which is read at the control rate).
    /// @param samples samples to advance.
    /// @return the new level, 0..1.
    float advance(int samples);

    /// @brief The current level without advancing.
    float value() const { return level; }

    /// @brief Current stage (used to release a voice once it idles).
    /// @return the stage.
    EnvStage stage() const { return stageValue; }

private:
    float level = 0.0f;         ///< current output 0..1
    EnvStage stageValue = EnvStage::idle;
    float fs = 48000.0f;        ///< sample rate
    float attackRate = 1.0f;    ///< per-sample one-pole rates, from @ref configure
    float decayRate = 1.0f;
    float releaseRate = 1.0f;
    float sustainLevel = 0.0f;
};

}  // namespace odyssey
