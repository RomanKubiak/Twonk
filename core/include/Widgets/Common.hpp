#pragma once

#include "imgui.h"

/// @file Common.hpp
/// @brief Shared helpers for the @ref widgets touch controls: tap detection and hexagon geometry.

/// @brief Touch widgets drawn with the @ref Theme ink/opacity scheme.
///
/// Each widget lives in its own file under Widgets/. They fire on release and only when the finger
/// did not move further than a small slop, so a drag can scroll without toggling.
namespace widgets {

/// @brief Whether the ImGui item just activated was a tap (release within the slop), not a drag.
bool isTap();

/// @brief Hexagon radius that fits @p size.
float hexRadius(ImVec2 size);

/// @brief Draw a filled hexagon marker.
void hexMarker(ImVec2 center, float radius, ImU32 fill);

/// @brief The wide, always-visible touch scrollbar used across the app, pushed for a scope.
struct ScrollStyle {
    float width;  ///< Scrollbar width in pixels.
    ScrollStyle();
    ~ScrollStyle();
    ScrollStyle(const ScrollStyle&) = delete;
    ScrollStyle& operator=(const ScrollStyle&) = delete;
};

/// @brief Internal helpers shared by the widgets, not part of the public surface.
namespace detail {

constexpr float rounding = 7.0f;  ///< Corner rounding for the rectangular widgets.

/// @brief Result of hit-testing a touch item.
struct Touch {
    bool tapped;  ///< Released as a tap (not a drag).
    bool held;    ///< Finger currently down on the item (as a tap, not a drag).
};

/// @brief Hit-test an invisible button of @p size and classify the touch.
Touch touchItem(const char* id, ImVec2 size);

/// @brief Fill @p points with the six corners of a pointy-top hexagon.
void hexPoints(ImVec2 center, float radius, ImVec2* points);

}  // namespace detail

}  // namespace widgets
