/// @file
/// @brief The modulation matrix: the hardware's sources and destinations.
#pragma once

#include "Config.hpp"

#include <cstdint>

namespace evolver {

/// @brief What can modulate, numbered as the manual's source table numbers it.
enum class ModSource : std::uint8_t {
    none = 0,
    sequence1, sequence2, sequence3, sequence4,
    lfo1, lfo2, lfo3, lfo4,
    filterEnv, vcaEnv, env3,
    externalPeak, externalFollower,
    pitchBend, modWheel, pressure, breath, foot,
    velocity, noteNumber, expression,
    noise, osc3, osc4,
    count,
};

/// @brief What can be modulated, in the manual's destination-table order.
///
/// The whole table the later operating systems show, 0 - 68 (ProgramSpec's destinationName,
/// and the CTRLR panel's lists): the envelopes' attack, decay and release times one by one,
/// the left (Filter 1) and right (Filter 2) lowpass apart, and the distortion. The sequencer's
/// own destinations above it (69 - 75: tempo, the MIDI outputs) are not here: none.
enum class ModDest : std::uint8_t {
    none = 0,
    osc1Freq, osc2Freq, osc3Freq, osc4Freq, oscAllFreq,
    osc1Level, osc2Level, osc3Level, osc4Level, oscAllLevel,
    noiseLevel, externalLevel,
    osc1Width, osc2Width, oscAllWidth,
    fm4to3, fm3to4, ring4to3, ring3to4,
    lowpassFreq, filterSplit, resonance, highpass, vcaAmount, pan,
    feedbackFreq, feedbackFilterAmount,
    delay1Time, delay2Time, delay3Time, delayAllTime,
    delay1Amount, delay2Amount, delay3Amount, delayAllAmount,
    delayFeedback1, delayFeedback2,
    lfo1Freq, lfo2Freq, lfo3Freq, lfo4Freq, lfoAllFreq,
    lfo1Amount, lfo2Amount, lfo3Amount, lfo4Amount, lfoAllAmount,
    env1Amount, env2Amount, env3Amount, envAllAmount,
    env1Attack, env2Attack, env3Attack, envAllAttack,     // 52
    env1Decay, env2Decay, env3Decay, envAllDecay,         // 56
    env1Release, env2Release, env3Release, envAllRelease, // 60
    filter1Freq, filter2Freq, filter1Res, filter2Res,     // 64: the left and the right lowpass
    distortion,                                           // 68
    count,
};
static_assert(static_cast<int>(ModDest::count) == 69, "the destination table runs 0 - 68");

/// General-purpose modulation slots, which the hardware has four of.
inline constexpr int modSlots = 4;

/// @brief One slot: a source, how much of it, and where it goes.
struct ModSlot {
    ModSource source = ModSource::none;
    ModDest destination = ModDest::none;
    float amount = 0.0f;        ///< -1..1
};

/// @brief A routing the hardware wires up itself, with only amount and
///        destination to set.
///
/// The four LFOs, envelope 3 and every MIDI controller each have one of these
/// built in, which is why a patch can modulate several things without touching
/// a general-purpose slot.
struct FixedRoute {
    ModDest destination = ModDest::none;
    float amount = 0.0f;        ///< -1..1
};

/// @brief Everything a modulator might be worth this control block.
///
/// Filled once per control block by the voice and handed to @ref ModMatrix,
/// which saves every destination asking each source for itself.
struct ModValues {
    float value[static_cast<int>(ModSource::count)] = {};

    /// @brief Store one source's value.
    /// @param source which source.
    /// @param amount its value, normally -1..1.
    void set(ModSource source, float amount) {
        value[static_cast<int>(source)] = amount;
    }

    /// @brief One source's value as it stands.
    float at(ModSource source) const { return value[static_cast<int>(source)]; }
};

/// @brief Sums every routing into one value per destination.
///
/// Destinations are summed rather than replaced, because several routings may
/// aim at the same place and the hardware adds them. What a destination's
/// units are is the reader's business: the matrix only ever deals in -1..1 and
/// the voice decides what a unit of "lowpass frequency" means.
class ModMatrix {
public:
    /// @brief Clear every destination.
    void clear();

    /// @brief Add one slot's contribution.
    /// @param slot the slot.
    /// @param values this block's source values.
    void apply(const ModSlot& slot, const ModValues& values);

    /// @brief Add one built-in routing's contribution.
    /// @param route the routing.
    /// @param source the source it is wired to.
    /// @param values this block's source values.
    void apply(const FixedRoute& route, ModSource source, const ModValues& values);

    /// @brief Read a destination.
    /// @param destination which one.
    /// @return the summed amount, normally -1..1 but not clamped: several
    ///         routings aiming at one place can legitimately exceed it.
    float at(ModDest destination) const;

private:
    /// @brief Add @p amount to @p destination, spreading the "all" variants.
    /// @param destination which destination.
    /// @param amount how much.
    void add(ModDest destination, float amount);

    float sum[static_cast<int>(ModDest::count)] = {};
};

}  // namespace evolver
