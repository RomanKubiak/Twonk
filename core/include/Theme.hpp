#pragma once

#include "imgui.h"

// Light theme: white background and a single dark ink colour for every element, told apart by
// opacity. Idle elements are faint, a touched element gets stronger and an enabled (on) element
// is nearly solid, with the background colour used for text on top of it.
class Theme {
public:
    static constexpr float idleAlpha = 0.09f;
    static constexpr float groupAlpha = 0.16f;
    static constexpr float outlineAlpha = 0.30f;
    static constexpr float touchedAlpha = 0.45f;
    static constexpr float enabledAlpha = 0.88f;
    static constexpr float labelAlpha = 0.55f;
    static constexpr float textAlpha = 0.92f;

    // Layout is designed for 800x480; everything scales with the window size
    static constexpr float designWidth = 800.0f;
    static constexpr float designHeight = 480.0f;
    static constexpr float baseFontSize = 17.0f;

    static void apply(float uiScale);
    static float scale() { return currentScale; }
    static float px(float designPixels) { return designPixels * currentScale; }

    static ImU32 background();
    static ImU32 ink(float alpha);
    static ImU32 accent(float alpha);
    static ImU32 onEnabled();

private:
    static inline float currentScale = 1.0f;
};
