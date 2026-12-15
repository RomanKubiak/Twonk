#pragma once

#include <cstddef>
#include <vector>

/// @file Screens.hpp
/// @brief Which display does what, and the geometry of a screen whose panel is mounted turned.

namespace screens {

/// @brief A display's size in pixels.
struct Size {
    int w = 0;   ///< Width.
    int h = 0;   ///< Height.
};

/// @brief The displays' jobs, as indexes into the list given to @ref assign; -1 = there is none.
struct Roles {
    int main = 0;     ///< The main screen: the largest that is not the strip.
    int small = -1;   ///< The small panel beside the controls.
    int strip = -1;   ///< The long one (the 8.8" DSI panel, 480x1920).
};

/// @brief Whether a display is a strip: at least three times as long as it is wide. KMS gives SDL
///        no usable names, and no other display here comes near (the widest is 16:9).
inline bool isStrip(const Size& s)
{
    const int longer = s.w > s.h ? s.w : s.h, shorter = s.w > s.h ? s.h : s.w;
    return shorter > 0 && longer >= 3 * shorter;
}

/// @brief Give each display its job. A strip on its own is the main screen: something has to be.
inline Roles assign(const std::vector<Size>& displays)
{
    Roles roles;
    const auto area = [&](int i) {
        const Size& s = displays[static_cast<std::size_t>(i)];
        return static_cast<long>(s.w) * s.h;
    };
    int largest = -1;
    for (int i = 0; i < static_cast<int>(displays.size()); ++i) {
        if (isStrip(displays[static_cast<std::size_t>(i)])) {
            if (roles.strip < 0) roles.strip = i;
        } else if (largest < 0 || area(i) > area(largest)) {
            largest = i;
        }
    }
    if (largest < 0) {
        roles.main = roles.strip < 0 ? 0 : roles.strip;
        roles.strip = -1;
        return roles;
    }
    roles.main = largest;
    for (int i = 0; i < static_cast<int>(displays.size()) && roles.small < 0; ++i)
        if (i != roles.main && !isStrip(displays[static_cast<std::size_t>(i)])) roles.small = i;
    return roles;
}

/// @brief A point.
struct Point {
    float x = 0.0f;   ///< Across.
    float y = 0.0f;   ///< Down.
};

/// @brief How the picture is turned on its panel: clockwise, in degrees (0, 90, 180 or 270).
///
/// The picture is laid out upright (a strip's is 1920x480) and shown on a panel that scans the
/// other way (480x1920). KMS cannot turn it - the Pi's planes only flip - and SDL's does not try.
struct Turn {
    int degrees = 0;   ///< Clockwise.
    Size panel;        ///< The panel, as it scans.

    /// @brief The picture's size as it is laid out.
    Size upright() const { return degrees % 180 == 0 ? panel : Size{panel.h, panel.w}; }

    /// @brief Where point @p p of the upright picture is on the panel.
    Point toPanel(Point p) const
    {
        const float w = static_cast<float>(panel.w), h = static_cast<float>(panel.h);
        switch (degrees) {
        case 90: return {w - p.y, p.x};
        case 180: return {w - p.x, h - p.y};
        case 270: return {p.y, h - p.x};
        default: return p;
        }
    }

    /// @brief Where point @p p of the panel (a finger) is on the upright picture.
    Point fromPanel(Point p) const
    {
        const float w = static_cast<float>(panel.w), h = static_cast<float>(panel.h);
        switch (degrees) {
        case 90: return {p.y, w - p.x};
        case 180: return {w - p.x, h - p.y};
        case 270: return {h - p.y, p.x};
        default: return p;
        }
    }
};

}  // namespace screens
