/// @file
/// @brief The hardware's own parameter numbering, so patches cross over.
///
/// These ids are not ours to choose: they are the Evolver's program parameter
/// numbers from the operation manual (August 2002), the same ones a program
/// dump carries and a NRPN edit addresses. Keeping them means a program read
/// out of the real synth can be poured straight into this one, which is the
/// only way a chained unit can sound like the one next to it.
#pragma once

#include <cstddef>
#include <cstdint>

namespace evolver {

/// @brief A program parameter, numbered as the hardware numbers it (0 - 127).
enum class Param : std::uint8_t {
    osc1Freq = 0, osc1Fine, osc1Shape, osc1Level,
    osc2Freq, osc2Fine, osc2Shape, osc2Level,
    osc3Freq, osc3Fine, osc3Shape, osc3Level,
    osc4Freq, osc4Fine, osc4Shape, osc4Level,

    filterFreq = 16, filterEnvAmount,
    filterAttack, filterDecay, filterSustain, filterRelease,
    resonance, filterKeyAmount,

    vcaLevel = 24, vcaEnvAmount,
    vcaAttack, vcaDecay, vcaSustain, vcaRelease,
    outputPan, programVolume,

    feedbackFreq = 32, feedbackAmount, grunge,
    delay1Time = 35, delay1Level,
    delayFeedbackToDelay, delayFeedbackToFilter,
    outputHack,

    lfo1Freq = 40, lfo1Shape, lfo1Amount, lfo1Dest,
    lfo2Freq, lfo2Shape, lfo2Amount, lfo2Dest,

    env3Amount = 48, env3Dest,
    env3Attack, env3Decay, env3Sustain, env3Release,

    triggerSelect = 54, keyOffTranspose,
    seq1Dest = 56, seq2Dest, seq3Dest, seq4Dest,

    externalVolume = 61, externalMode, inputHack,
    oscSlop = 69,

    highpassFreq = 84,
    mod1Source, mod1Amount, mod1Dest,
    linearEnvelopes = 88, vcaEnvVelocity,
    mod2Source = 90, mod2Amount, mod2Dest,
    mod3Source = 93, mod3Amount, mod3Dest,
    mod4Source = 96, mod4Amount, mod4Dest,

    delay2Time = 99, delay2Level,
    delay3Time = 101, delay3Level,
    distortion = 103,

    lfo4Freq = 108, lfo4Shape, lfo4Amount, lfo4Dest,
    env3Delay = 112, env3Velocity,
    extPeakAmount, extPeakDest,
    extFollowerAmount, extFollowerDest,
    velocityAmount = 118, velocityDest,
    modWheelAmount, modWheelDest,
    pressureAmount, pressureDest,
    breathAmount, breathDest,
    footAmount, footDest,

    count = 128,
};

/// Program parameters in a dump, as the hardware packs them.
inline constexpr std::size_t programParamCount = 128;
/// Sequencer bytes in a dump: four rows of sixteen steps.
inline constexpr std::size_t sequenceByteCount = 64;
/// What a program dump carries before packing.
inline constexpr std::size_t programByteCount = programParamCount + sequenceByteCount;

/// @brief The inclusive range a parameter accepts, from the manual.
struct ParamRange {
    std::uint8_t min;
    std::uint8_t max;
};

/// @brief The range of @p id.
/// @param id a program parameter.
/// @return its inclusive range; {0, 127} for anything not yet tabulated.
/// @note Only the parameters the engine reads are tabulated so far; the rest
///       fall through to the permissive default rather than pretending to a
///       precision this file does not have. See scripture/parameters.md.
ParamRange rangeOf(Param id);

/// @brief Scale a hardware value onto 0..1 using the parameter's own range.
/// @param id a program parameter.
/// @param value the hardware's value.
/// @return 0..1.
float unitOf(Param id, std::uint8_t value);

}  // namespace evolver
