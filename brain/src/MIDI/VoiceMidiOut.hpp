#pragma once

#include "imgui.h"

class Parameters;

/// @file VoiceMidiOut.hpp
/// @brief A board voice's MIDI OUT as two list controls, for the ROLL and 1601 headers.
///
/// In a file of its own because the board's pages use the board's own ParamKind, which the core's
/// Parameters.hpp would collide with.

/// @brief Draw voice @p voice's MIDI OUT (destination, channel) at @p pos.
/// @return the width taken, 0 when the parameters are not there.
float drawVoiceMidiOut(Parameters& params, int voice, ImVec2 pos, float height, float gap);

/// @brief A MIDI OUT chooser over what CONFIG > MIDI makes available (MidiHub::outputChoices),
///        on @p destination. @return true when the pick changed.
bool midiOutChoice(const char* id, const char* title, int& destination, ImVec2 size, const char* prefix = "");
