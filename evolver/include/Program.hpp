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

/// @brief Free-running LFO rate in Hz for a raw 0 - 150 value.
float lfoHertz(int value);

}  // namespace evolver
