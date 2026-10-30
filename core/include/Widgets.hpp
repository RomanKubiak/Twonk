#pragma once

#include "imgui.h"

// Touch widgets drawn with the Theme's ink/opacity scheme. They fire on release and only when
// the finger did not move further than a small slop, so a drag can scroll without toggling.
class Widgets {
public:
    enum class Icon { play, pause, stop };

    static bool button(const char* id, const char* label, ImVec2 size, bool enabled = false, bool disabled = false);
    static bool iconButton(const char* id, Icon icon, ImVec2 size, bool enabled = false);
    static bool hexStep(const char* id, ImVec2 size, bool on, bool playhead, bool grouped);
    // outlined hexagon opening a track's options; solid while open, flagged = small accent mark
    static bool hexOptions(const char* id, ImVec2 size, bool open, const char* label, bool flagged);
    static float hexRadius(ImVec2 size);
    static void hexMarker(ImVec2 center, float radius, ImU32 fill);
    // "-  value  +" control, returns -1, 0 or +1
    static int stepper(const char* id, const char* value, ImVec2 size);

    static ImVec2 textSize(const char* text, float fontSize);
    static void text(ImVec2 pos, const char* text, float fontSize, ImU32 color);
    static void textCentered(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color);
    static void textLeft(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color);

    static bool isTap();
};
