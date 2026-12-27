/// @file
/// @brief A program's raw parameter values, decoded into what the voice reads.
#pragma once

#include "Patch.hpp"

#include <cstdint>

namespace evolver {

/// @brief Decode program parameter @p number with raw @p value into @p patch.
///
/// Values are the hardware's (see ProgramSpec.hpp): a bipolar amount is 0 - 198,
/// an envelope time 0 - 110, and so on. Parameters this engine does not model
/// yet - the sequencer, the trigger and key modes, the fixed controller routes -
/// change nothing here; the raw value is still kept by the engine and goes back
/// out in a dump, so a program survives a round trip intact.
void applyProgramParam(Patch& patch, int number, int value);

/// @brief Envelope stage time in seconds for a raw 0 - 110 value: 1 ms to 10 s, exponential.
float envelopeSeconds(int value);

/// @brief The times an envelope's stages take for their 0 - 110 steps, as the voice's
///        envelopes read them (the measured tables: attack the whole ramp, decay and release
///        their time constants). Fractions and steps past either end (modulation) are taken:
///        clamped to 0 - 110.
float envelopeAttack(float step);
float envelopeDecay(float step);
float envelopeRelease(float step);

/// @brief Free-running LFO rate in Hz for a raw 0 - 150 value.
float lfoHertz(int value);

/// @brief A 0..1 amount on the scale the unit gives every sustain, Filter Key Amount and VCA Velocity.
float bentAmount(float unitAmount);
/// @brief A delay tap's time in seconds for its setting, 0 - 150.
float delaySeconds(float step);
/// @brief An LFO's route amount (0..1) for 0 - 100 steps of its Amount.
float lfoAmount(float steps);

}  // namespace evolver
