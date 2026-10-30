#pragma once

#include "imgui.h"

/// @brief One screen selectable from the bottom menu bar.
class View {
public:
    virtual ~View() = default;

    /// @brief Short name shown on the menu bar tab.
    virtual const char* name() const = 0;

    /// @brief Draw the view's content.
    /// @param pos  Top-left corner, in screen pixels.
    /// @param size Area available to the view, in pixels.
    virtual void draw(ImVec2 pos, ImVec2 size) = 0;
};
