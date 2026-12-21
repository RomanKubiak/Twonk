#pragma once

#include "imgui.h"

class NoteSource;

/// @file KeyStrip.hpp
/// @brief The keyboard row under a note sequencer (see KeyTrigger.hpp).
namespace widgets {

/// @brief The row's height on this screen.
float keyStripHeight();
/// @brief KEYS: how a key plays it, on which boundary it starts, one key or one a lane, TRANSPOSE;
///        and a lamp a lane. Every frame.
void keyStrip(NoteSource& source, ImVec2 pos, ImVec2 size);

}  // namespace widgets
