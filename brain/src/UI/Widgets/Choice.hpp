#pragma once

#include "imgui.h"

#include <functional>
#include <string>

/// @file Choice.hpp
/// @brief "-  name  +" control whose name opens a scrolling list of every option.

namespace widgets {

/// @brief Supplies the name of option @p index.
using ChoiceName = std::function<std::string(int index)>;

/// @brief "-  name  +": the buttons step through the options, and tapping the name opens a
/// window listing all of them, which scrolls when they do not fit.
///
/// Stepping one at a time is fine for three options and hopeless for seventy, so every
/// such control in the UI gets the list as well. The list is drawn once per frame by
/// @ref drawChoicePicker, on top of everything, and the pick reaches the control the next
/// time it is drawn.
///
/// @param id     ImGui id, unique in the current id scope.
/// @param title  Heading of the list window.
/// @param index  The selected option; changed when the user steps or picks.
/// @param count  How many options there are.
/// @param name   Names an option; also used for the label in the middle.
/// @param size   Size of the whole control.
/// @param wrap   Whether stepping past either end comes round to the other.
/// @return @c true when @p index changed this frame.
bool choice(const char* id, const char* title, int& index, int count, const ChoiceName& name,
            ImVec2 size, bool wrap = false);

/// @brief How the last @ref choice drawn changed: -1 or +1 for its - or + button, 0 for a pick
///        from the list (or no change), so a caller can step past an option it refuses.
int choiceStep();

/// @brief A @ref choice over the whole numbers @p lowest..@p highest.
/// @param value  The number; changed when the user steps or picks.
/// @param format printf format for one number, e.g. "%d BPM".
/// @return @c true when @p value changed this frame.
/// @param id     ImGui id.
/// @param title  Drawn above the value.
/// @param lowest,highest The range, inclusive.
/// @param size   The cell it fills.
bool choiceRange(const char* id, const char* title, int& value, int lowest, int highest,
                 const char* format, ImVec2 size);

/// @brief A combo box: the chosen option's name with an arrow; a tap drops the options down
///        under it (above, when they would run off the screen), a tap on one picks it and
///        closes the list, a tap anywhere else closes it. For a few options (all of them show).
/// @param id    ImGui id, unique in the current id scope.
/// @param index The selected option; changed by a pick.
/// @param count How many options there are.
/// @param name  Names an option.
/// @param size  Size of the closed box (each row of the list is as tall, at least 34 px).
/// @return @c true when @p index changed this frame.
bool combo(const char* id, int& index, int count, const ChoiceName& name, ImVec2 size);

/// @brief Draw the list window if a @ref choice opened it. Call once per frame, last.
/// @param pos  Top-left of the area the window covers.
/// @param size Size of that area.
void drawChoicePicker(ImVec2 pos, ImVec2 size);
/// @brief The on-screen QWERTY keyboard with its text field on top, typing into @p text
///        (lower case; DEL, SPACE, CLEAR) - the long lists' search, for any text. A computer's keyboard types into it too.
/// @return 1 when that one's ENTER was hit, -1 for its ESC, else 0.
int textKeyboard(ImVec2 pos, ImVec2 size, std::string& text);

}  // namespace widgets
