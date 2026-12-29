#pragma once

#include "imgui.h"

#include <string>

namespace rec { class Target; }

/// @file RecordStrip.hpp
/// @brief The recording row under a sequencer (see NoteRecorder.hpp).

namespace widgets {

/// @brief The row's height on this screen.
float recordStripHeight();
/// @brief REC: STEP and REALTIME, ONE or TWO VOICES, the lane; step mode's REST, TIE, BACK; CLEAR.
///        Draws it and runs the recorder on @p target while @p owner records. Every frame.
void recordStrip(const std::string& owner, rec::Target& target, ImVec2 pos, ImVec2 size);
/// @brief A red frame round the step the next note goes on.
void recordCursor(ImVec2 a, ImVec2 b);

}  // namespace widgets
