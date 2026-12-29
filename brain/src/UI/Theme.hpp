#pragma once

#include "imgui.h"

/// @file Theme.hpp
/// @brief The interface's colours, opacities and pixel scale.

/// @brief One background and a single ink colour for everything: dark on white, or the
/// same two swapped for the dark theme.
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
    static constexpr float labelAlpha = 0.72f;    ///< Secondary labels.
    static constexpr float textAlpha = 0.92f;     ///< Primary text.

    static constexpr float designWidth = 800.0f;  ///< Layout is designed for 800x480 and scaled.
    static constexpr float designHeight = 480.0f; ///< Design canvas height.
    static constexpr float baseFontSize = 17.0f;  ///< Font size at scale 1.0.

    /// @brief Set the global UI scale from the real output size.
    /// @param uiScale Multiplier applied to every @ref px() and font size.
    static void apply(float uiScale);

    /// @brief Switch between the light theme and the dark one.
    /// @param on @c true for light ink on a dark background.
    static void setDark(bool on);
    static bool isDark() { return dark; }  ///< @brief Whether the dark theme is on.

    /// @brief Current UI scale factor.
    static float scale() { return currentScale; }

    /// @brief Convert a design-space length to device pixels at the current scale.
    static float px(float designPixels) { return designPixels * currentScale; }
    /// @brief Set the scale @ref px uses, without touching the ImGui style: for switching
    ///        between two screens whose contexts already hold their own styles.
    static void setScale(float uiScale) { currentScale = uiScale; }

    static ImU32 background();        ///< @brief The page background colour.
    static ImU32 ink(float alpha);   ///< @brief The ink colour at @p alpha opacity.
    static ImU32 accent(float alpha);///< @brief The accent colour at @p alpha opacity.
    static ImU32 onEnabled();        ///< @brief Text/content colour drawn over an enabled fill.
    /// @brief The colour between @p a (t = 0) and @p b (t = 1).
    static ImU32 mix(ImU32 a, ImU32 b, float t);
    /// @brief Near-black or white, whichever reads better on @p color.
    static ImU32 contrastOn(ImU32 color);

    /// @brief Makes @ref accent return a track's colour for as long as it is in scope.
    class AccentScope {
    public:
        /// @brief From now on @p color; scopes may be nested, each gives back what it found.
        explicit AccentScope(ImU32 color);
        ~AccentScope();
        AccentScope(const AccentScope&) = delete;
        AccentScope& operator=(const AccentScope&) = delete;
    private:
        ImVec4 previous;  ///< The accent to restore.
    };

    /// @brief Makes @ref ink and @ref background other colours for as long as it is in scope,
    ///        so the widgets drawn meanwhile take them: a panel with a look of its own (the ODDY
    ///        panel, light or dark) inside a screen in the app's theme. The ImGui style is left as
    ///        it is.
    class PaletteScope {
    public:
        /// @brief From now on these two; the ones before come back at its end.
        PaletteScope(ImVec4 ink, ImVec4 background);
        ~PaletteScope();
        PaletteScope(const PaletteScope&) = delete;
        PaletteScope& operator=(const PaletteScope&) = delete;
    private:
        ImVec4 previousInk, previousBackground;  ///< The colours to restore.
    };

private:
    static inline float currentScale = 1.0f;  ///< Global scale set by apply().
public:
    /// @brief The monospaced font, for numbers that must not move about as they change (the
    ///        transport bar's readouts); null until the fonts are loaded (then the usual one).
    static inline ImFont* mono = nullptr;
private:
    static inline bool dark = false;          ///< Whether @ref setDark turned the dark theme on.
    static inline ImVec4 currentAccent{1.0f, 0.36f, 0.12f, 1.0f};  ///< Colour @ref accent returns.
};
