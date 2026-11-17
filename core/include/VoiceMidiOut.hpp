#pragma once

#include "imgui.h"

class Parameters;

/// @file VoiceMidiOut.hpp
/// @brief A board voice's MIDI OUT as two list controls, for the ROLL and 1601 headers.
///
/// Apart from SynthView because that file uses the board's own ParamKind, which the core's
/// Parameters.hpp would collide with.

/// @brief Draw voice @p voice's MIDI OUT (destination, channel) at @p pos.
/// @return the width taken, 0 when the parameters are not there.
float drawVoiceMidiOut(Parameters& params, int voice, ImVec2 pos, float height, float gap);
