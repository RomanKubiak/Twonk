#include "Widgets/Knob.hpp"

#include "Theme.hpp"
#include "Widgets/Text.hpp"

#include <algorithm>
#include <cmath>

namespace widgets {

namespace {

constexpr float pi = 3.14159265f;
constexpr float sweepStart = 0.75f * pi;    ///< the 7 o'clock end of the scale
constexpr float sweep = 1.5f * pi;          ///< 270 degrees to the 5 o'clock end

ImU32 grey(float level, float alpha = 1.0f)
{
    const int v = static_cast<int>(std::clamp(level, 0.0f, 1.0f) * 255.0f);
    return IM_COL32(v, v, v, static_cast<int>(alpha * 255.0f));
}

}  // namespace

bool knob(const char* id, ImVec2 size, float* value, const char* label, const char* text)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float labelH = Theme::px(16.0f);
    const float textH = Theme::px(16.0f);
    const float bodyH = size.y - labelH - textH;
    const float radius = std::max(4.0f, std::min(size.x, bodyH) * 0.5f - Theme::px(8.0f));
    const ImVec2 centre(pos.x + size.x * 0.5f, pos.y + labelH + bodyH * 0.5f);

    ImGui::PushID(id);
    ImGui::InvisibleButton("knob", size);
    bool changed = false;
    if (ImGui::IsItemActive()) {
        const float dy = ImGui::GetIO().MouseDelta.y;
        if (dy != 0.0f) {
            const float travel = std::max(Theme::px(120.0f), radius * 6.0f);
            *value = std::clamp(*value - dy / travel, 0.0f, 1.0f);
            changed = true;
        }
    }
    const bool active = ImGui::IsItemActive();
    ImGui::PopID();

    // the scale: ticks around the sweep, in the panel's ink so it reads on either theme
    const float scaleR = radius + Theme::px(6.0f);
    for (int t = 0; t <= 10; ++t) {
        const float a = sweepStart + sweep * static_cast<float>(t) / 10.0f;
        const float inner = scaleR - Theme::px(t % 5 == 0 ? 4.0f : 2.5f);
        draw->AddLine(ImVec2(centre.x + std::cos(a) * inner, centre.y + std::sin(a) * inner),
                      ImVec2(centre.x + std::cos(a) * scaleR, centre.y + std::sin(a) * scaleR),
                      Theme::ink(Theme::labelAlpha), Theme::px(1.3f));
    }

    // the knob: a dark knurled rim, then a brushed silver cap lit from the top left
    draw->AddCircleFilled(centre, radius, grey(0.30f), 40);
    for (int k = 0; k < 28; ++k) {   // the knurling
        const float a = 2.0f * pi * static_cast<float>(k) / 28.0f;
        draw->AddLine(ImVec2(centre.x + std::cos(a) * radius * 0.86f, centre.y + std::sin(a) * radius * 0.86f),
                      ImVec2(centre.x + std::cos(a) * radius, centre.y + std::sin(a) * radius), grey(0.55f), Theme::px(1.0f));
    }
    const float capR = radius * 0.80f;
    constexpr int rings = 10;
    for (int r = 0; r < rings; ++r) {   // light falls off from the top left
        const float f = static_cast<float>(r) / static_cast<float>(rings - 1);
        const float rr = capR * (1.0f - 0.85f * f);
        const ImVec2 c(centre.x - capR * 0.18f * f, centre.y - capR * 0.18f * f);
        draw->AddCircleFilled(c, rr, grey(0.66f + 0.26f * f), 36);
    }
    draw->AddCircle(centre, capR, grey(0.45f), 36, Theme::px(1.0f));
    if (active) draw->AddCircle(centre, radius + Theme::px(2.0f), Theme::accent(0.9f), 40, Theme::px(2.0f));

    // the pointer
    const float a = sweepStart + sweep * std::clamp(*value, 0.0f, 1.0f);
    draw->AddLine(ImVec2(centre.x + std::cos(a) * capR * 0.25f, centre.y + std::sin(a) * capR * 0.25f),
                  ImVec2(centre.x + std::cos(a) * capR * 0.95f, centre.y + std::sin(a) * capR * 0.95f), grey(0.08f),
                  Theme::px(2.5f));

    textCentered(pos, ImVec2(pos.x + size.x, pos.y + labelH), label, Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
    textCentered(ImVec2(pos.x, pos.y + size.y - textH), ImVec2(pos.x + size.x, pos.y + size.y), text, Theme::px(12.0f),
                 Theme::ink(Theme::textAlpha));
    return changed;
}

}  // namespace widgets
