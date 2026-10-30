#pragma once

#include "View.hpp"

#include <string>

/// @brief Stand-in @ref View for screens that are not built yet; shows a name and a description.
class PlaceholderView : public View {
public:
    /// @brief Construct the placeholder.
    /// @param name        Tab name.
    /// @param description Line shown in the empty view.
    PlaceholderView(std::string name, std::string description);

    const char* name() const override { return viewName.c_str(); }
    void draw(ImVec2 pos, ImVec2 size) override;

private:
    std::string viewName;         ///< Tab name.
    std::string viewDescription;  ///< Explanatory line drawn in the body.
};
