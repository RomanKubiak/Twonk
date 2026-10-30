#pragma once

#include "imgui.h"

/// @brief Light theme: white background and a single dark ink colour for everything.
///
/// Elements are told apart by opacity: idle elements are faint, a touched element gets stronger
/// and an enabled (on) element is nearly solid, with the background colour used for text on top.
class Theme {
public:
    static constexpr float idleAlpha = 0.09f;     ///< Resting element fill.
    static constexpr float groupAlpha = 0.16f;    ///< Grouped/secondary fill.
    static constexpr float outlineAlpha = 0.30f;  ///< Outlines.
    static constexpr float touchedAlpha = 0.45f;  ///< Element under a finger.
    static constexpr float enabledAlpha = 0.88f;  ///< Enabled/"on" element.
    static constexpr float labelAlpha = 0.55f;    ///< Secondary labels.
    static constexpr float textAlpha = 0.92f;     ///< Primary text.

    static constexpr float designWidth = 800.0f;  ///< Layout is designed for 800x480 and scaled.
    static constexpr float designHeight = 480.0f; ///< Design canvas height.
    static constexpr float baseFontSize = 17.0f;  ///< Font size at scale 1.0.

    /// @brief Set the global UI scale from the real output size.
    /// @param uiScale Multiplier applied to every @ref px() and font size.
    static void apply(float uiScale);

    /// @brief Current UI scale factor.
    static float scale() { return currentScale; }

    /// @brief Convert a design-space length to device pixels at the current scale.
    static float px(float designPixels) { return designPixels * currentScale; }

    static ImU32 background();        ///< @brief The page background colour.
    static ImU32 ink(float alpha);   ///< @brief The ink colour at @p alpha opacity.
    static ImU32 accent(float alpha);///< @brief The accent colour at @p alpha opacity.
    static ImU32 onEnabled();        ///< @brief Text/content colour drawn over an enabled fill.

private:
    static inline float currentScale = 1.0f;  ///< Global scale set by apply().
};
