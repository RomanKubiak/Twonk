#pragma once

#include "imgui.h"

/// @file Stepper.hpp
/// @brief "-  value  +" stepper control.

namespace widgets {

/// @brief "-  value  +" stepper control.
/// @return -1, 0 or +1 for the decrement, no-op or increment tap.
int stepper(const char* id, const char* value, ImVec2 size);

}  // namespace widgets
