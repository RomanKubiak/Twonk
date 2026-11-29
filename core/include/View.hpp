#pragma once

#include "imgui.h"

#include <array>

/// @brief One screen selectable from the bottom menu bar.
class View {
public:
    virtual ~View() = default;

    /// @brief Short name shown on the menu bar tab.
    virtual const char* name() const = 0;

    /// @brief Another name the view answers to (for --view), or nullptr.
    virtual const char* alias() const { return nullptr; }

    /// @brief Colours of a tab: up to four bands drawn side by side, or none for the plain look.
    struct TabColours {
        std::array<ImU32, 5> bands{};  ///< left to right (top to bottom when @ref across)
        int count = 0;                 ///< bands in use; 0 = the plain tab
        bool across = false;           ///< stripes across the tab rather than bands side by side
    };
    /// @brief How the view's tab is coloured.
    virtual TabColours tabColours() const { return {}; }

    /// @brief Draw the view's content.
    /// @param pos  Top-left corner, in screen pixels.
    /// @param size Area available to the view, in pixels.
    virtual void draw(ImVec2 pos, ImVec2 size) = 0;
};
