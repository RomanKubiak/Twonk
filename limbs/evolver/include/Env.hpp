/// @file
/// @brief Delay-attack-decay-sustain-release envelope.
#pragma once

#include "Patch.hpp"

namespace evolver {

/// @brief One envelope generator, advanced a sample at a time.
///
/// The Evolver's envelopes carry a delay stage ahead of the attack, which is
/// what the sequencer leans on to stagger a sound across its rows.
class Env {
public:
    /// @brief Prepare the envelope for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Recompute the stage rates from @p patch.
    /// @param patch the envelope's settings.
    /// @note Cheap enough for the control rate; not for every sample.
    void configure(const EnvPatch& patch);

    /// @brief Begin a note.
    /// @param velocity 0..1, which scales the output if the patch asks for it.
    void gateOn(float velocity);

    /// @brief Release a note.
    void gateOff();

    /// @brief Advance one sample.
    /// @return the envelope's level, 0..1.
    float tick();

    /// @brief Whether the envelope has finished releasing.
    /// @return true once it is silent and idle.
    bool idle() const { return stage == Stage::idle; }

private:
    /// @brief Which part of the envelope is running.
    enum class Stage : std::uint8_t { idle = 0, delay, attack, decay, sustain, release };

    float fs = 44100.0f;
    Stage stage = Stage::idle;
    float level = 0.0f;         ///< current output
    float scale = 1.0f;         ///< velocity scaling applied at gate on
    float delaySamples = 0.0f;  ///< how long the delay stage lasts
    float waited = 0.0f;        ///< how far into the delay stage
    float attackRate = 1.0f;    ///< per-sample rise
    float decayRate = 1.0f;     ///< share of the way to sustain covered each sample
    float releaseRate = 1.0f;   ///< share of the level lost each sample
    float sustainLevel = 0.7f;
    bool linear = false;        ///< Exp/Lin Env: straight segments
    float decayStep = 0.0f, releaseStep = 0.0f;   ///< linear: the fall a sample (of the whole range)
    EnvPatch last;              ///< what the rates were worked out from
    bool configured = false;
};

}  // namespace evolver
