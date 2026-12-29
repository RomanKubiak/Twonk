#pragma once

#include "View.hpp"

#include <string>

/// @file PlaceholderView.hpp
/// @brief A page that is not built yet.

/// @brief Stand-in @ref View for screens that are not built yet; shows a name and a description.
class PlaceholderView : public View {
public:
    /// @brief Construct the placeholder.
    /// @param name        Tab name.
    /// @param description Line shown in the empty view.
    /// @param colour      Tab colour, or 0 for the plain tab.
    PlaceholderView(std::string name, std::string description, ImU32 colour = 0);

    const char* name() const override { return viewName.c_str(); }
    void draw(ImVec2 pos, ImVec2 size) override;
    TabColours tabColours() const override;

private:
    std::string viewName;         ///< Tab name.
    std::string viewDescription;  ///< Explanatory line drawn in the body.
    ImU32 tabColour = 0;          ///< Its tab's colour, 0 for none.
};
