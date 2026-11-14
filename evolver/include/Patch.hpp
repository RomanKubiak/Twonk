/// @file
/// @brief The decoded form of a program: what the engine reads per sample.
#pragma once

#include "Config.hpp"

#include <cstdint>

namespace evolver {

/// @brief Shape of an analog oscillator (3 and 4).
///
/// The hardware's shape parameter runs 0 - 102: four named waves, then a pulse
/// whose width is the rest of the range.
enum class AnalogWave : std::uint8_t { sawtooth = 0, triangle, sawTriangle, pulse };

/// @brief What the digital oscillators (1 and 2) are.
///
/// The hardware has one answer; this engine offers two, because they are
/// genuinely different instruments rather than two settings of one. See
/// @ref PpgTable.
enum class DigitalMode : std::uint8_t {
    vsShape = 0,    ///< one of the 128 Prophet VS waveshapes, as the Evolver has
    ppgSweep,       ///< a position swept through a PPG-style table
    ppgStepped,     ///< the same, stepping between waves rather than blending
};

/// @brief Shape of an LFO.
enum class LfoWave : std::uint8_t { triangle = 0, reverseSaw, sawtooth, pulse, random };

/// @brief How many poles the lowpass runs with.
///
/// Two poles is gentle and never self-oscillates; four is the Curtis in full,
/// and resonates on its own at the top of its range.
enum class FilterPoles : std::uint8_t { two = 0, four };

/// @brief One oscillator's settings.
struct OscPatch {
    float semitone = 36.0f;     ///< 0 - 120 from the hardware, as semitones
    float fine = 0.0f;          ///< -50 .. +50 cents
    float level = 0.0f;         ///< 0..1
    AnalogWave wave = AnalogWave::sawtooth;  ///< analog oscillators only
    float pulseWidth = 0.5f;    ///< analog pulse only, 0.05..0.95
    std::uint8_t shape = 0;     ///< digital oscillators in @ref DigitalMode::vsShape
    DigitalMode mode = DigitalMode::vsShape;  ///< digital oscillators only
    std::uint8_t table = 0;     ///< PPG modes: which wavetable
    float wavePosition = 0.0f;  ///< PPG modes: 0..1 across that table's waves
    bool sync = false;          ///< oscillator 4 hard-synced to 3
    bool fm = false;            ///< oscillator 2 frequency-modulated by 1
    bool ringMod = false;       ///< oscillator 2 ring-modulated with 1
};

/// @brief A delay-decay envelope with the four familiar stages.
struct EnvPatch {
    float delay = 0.0f;         ///< seconds before the attack starts
    float attack = 0.002f;      ///< seconds
    float decay = 0.2f;         ///< seconds
    float sustain = 0.7f;       ///< 0..1
    float release = 0.2f;       ///< seconds
    float amount = 1.0f;        ///< how far it moves its destination, -1..1
    float velocity = 0.0f;      ///< how much velocity scales @ref amount
};

/// @brief One LFO.
struct LfoPatch {
    float rateHz = 1.0f;        ///< free-running rate
    LfoWave wave = LfoWave::triangle;
    float amount = 0.0f;        ///< 0..1
    std::uint8_t destination = 0;   ///< index into the hardware's destination table
    bool synced = false;        ///< locked to the clock rather than free
};

/// @brief The stereo lowpass pair, which is one filter per channel.
struct FilterPatch {
    float semitone = 100.0f;    ///< cutoff in semitone steps, as the hardware counts
    float resonance = 0.0f;     ///< 0..1
    float keyAmount = 0.0f;     ///< 0..1 keyboard tracking
    float envAmount = 0.0f;     ///< -1..1
    FilterPoles poles = FilterPoles::four;
};

/// @brief The delay line: one tap so far, of the hardware's three.
struct DelayPatch {
    float timeSeconds = 0.2f;
    float level = 0.0f;         ///< 0..1
    float feedbackToDelay = 0.0f;   ///< 0..1
    float feedbackToFilter = 0.0f;  ///< 0..1
};

/// @brief Everything one voice needs.
struct Patch {
    OscPatch osc[oscCount];
    FilterPatch filter;
    EnvPatch filterEnv;
    EnvPatch vcaEnv;
    EnvPatch env3;
    LfoPatch lfo[lfoCount];
    DelayPatch delay;

    float vcaLevel = 0.8f;      ///< 0..1
    float pan = 0.0f;           ///< -1 left .. +1 right
    float programVolume = 0.8f; ///< 0..1
    float feedbackAmount = 0.0f;///< 0..1, the analog feedback path
    float feedbackSemitone = 0.0f;
    bool grunge = false;        ///< the hardware's one-bit dirt switch
    float distortion = 0.0f;    ///< 0..1, from the output hack amount
};

}  // namespace evolver
