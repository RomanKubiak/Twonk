#pragma once

#include "View.hpp"

#include <vector>

/// @file MenuBar.hpp
/// @brief The bar at the bottom, a tab for each view.

/// @brief Global bottom bar that switches between the registered @ref View screens.
class MenuBar {
public:
    /// @brief Construct over the views to switch between (not owned; must outlive the bar).
    explicit MenuBar(std::vector<View*> views);

    /// @brief Bar height in pixels.
    static float height();

    /// @brief Draw the bar and handle tab taps.
    /// @param pos   Top-left corner in pixels.
    /// @param width Bar width in pixels.
    void draw(ImVec2 pos, float width);

    /// @brief The currently selected view.
    View& current() { return *viewList[currentIndex]; }

    /// @brief Select a view by name.
    /// @param name View name to match.
    /// @return @c true if a view matched and was selected.
    bool select(const char* name);
    /// @brief Select the tab at @p index, from 0 at the left; past the last: nothing happens.
    void select(std::size_t index) { if (index < viewList.size()) currentIndex = index; }

private:
    std::vector<View*> viewList;  ///< Views in tab order (not owned).
    size_t currentIndex = 0;      ///< Index of the selected view.
};
