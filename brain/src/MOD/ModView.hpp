#pragma once

#include "ModMatrix.hpp"
#include "UI/View.hpp"
#include "UI/Widgets/PathPicker.hpp"

#include <functional>
#include <string>
#include <vector>

/// @file ModView.hpp
/// @brief The small screen's MOD page: the control routes.

/// @brief The MOD screen: the routes of the @ref ModMatrix, one row each.
///
/// A row is [source] [amount] [destination]: the source and destination are picked by their
/// paths (PathPicker.hpp) among what the session has, the amount a slider from -100% to +100%,
/// with the route's live output drawn under it.
class ModView : public View {
public:
    explicit ModView(ModMatrix& matrix);   ///< @brief Construct over the routes (not owned).

    /// @name What there is to route, set by the app
    /// @{
    /// @brief What can drive a route, by its path.
    std::function<widgets::PathEntries()> sources, targets;   ///< what a route can drive, by its path
    std::function<std::vector<std::string>(const std::string& key)> path;   ///< @brief Where a route's end is, in use or not.
    widgets::PathMeter meter;                                               ///< @brief What a source gives now.
    std::function<void()> look;   ///< @brief Called for the first seconds the page is shown: look for the controls.
    /// @}

    const char* name() const override { return "MOD"; }
    void draw(ImVec2 pos, ImVec2 size) override;

private:
    ModMatrix& matrix;        ///< The routes (not owned).
    double drawnAt = -100.0;
    double openedAt = 0.0;
};
