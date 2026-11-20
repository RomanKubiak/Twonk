#include "Widgets/Hardware.hpp"

#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <cmath>

namespace widgets {

namespace {

ImU32 grey(int v, int alpha = 255)
{
    v = std::clamp(v, 0, 255);
    return IM_COL32(v, v, v, alpha);
}

/// @brief A small LED: red and glowing when lit, a dull red when not.
void led(ImDrawList* draw, ImVec2 c, float r, bool lit)
{
    if (lit) {
        draw->AddCircleFilled(c, r * 2.2f, IM_COL32(255, 60, 40, 60), 20);
        draw->AddCircleFilled(c, r, IM_COL32(255, 52, 36, 255), 16);
        draw->AddCircleFilled(ImVec2(c.x - r * 0.3f, c.y - r * 0.3f), r * 0.4f, IM_COL32(255, 190, 170, 255), 10);
    } else {
        draw->AddCircleFilled(c, r, IM_COL32(70, 26, 22, 255), 16);
    }
    draw->AddCircle(c, r, IM_COL32(0, 0, 0, 140), 16, 1.0f);
}

}  // namespace

bool keyCap(const char* id, ImVec2 size, const char* label, bool lit, CapStyle style)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, size);
    const bool pressed = ImGui::IsItemActive();
    const bool tapped = ImGui::IsItemDeactivated() && ImGui::IsItemHovered() && isTap();

    const float ledH = Theme::px(12.0f);
    const float labelH = label && *label ? Theme::px(14.0f) : 0.0f;
    const float capW = std::min(size.x - Theme::px(6.0f), (size.y - ledH - labelH) * 1.7f);
    const float capH = size.y - ledH - labelH - Theme::px(3.0f);
    const float r = Theme::px(4.0f);
    led(draw, ImVec2(pos.x + size.x * 0.5f, pos.y + ledH * 0.5f), Theme::px(3.2f), lit);

    // the cap: a shadow under it, then the plastic, lit from above; pressed, it sinks
    const float sink = pressed ? Theme::px(1.5f) : 0.0f;
    const ImVec2 c0(pos.x + (size.x - capW) * 0.5f, pos.y + ledH + sink);
    const ImVec2 c1(c0.x + capW, c0.y + capH - sink);
    draw->AddRectFilled(ImVec2(c0.x, c0.y + Theme::px(2.0f)), ImVec2(c1.x, c1.y + Theme::px(2.5f) - sink), grey(0, 90), r);
    const bool black = style == CapStyle::black;
    const int top = black ? (pressed ? 46 : 62) : (pressed ? 196 : 236);
    const int bottom = black ? (pressed ? 18 : 26) : (pressed ? 160 : 186);
    // one smooth gradient, lit from above, inside the rounded outline
    draw->AddRectFilled(c0, c1, grey(bottom), r);
    draw->AddRectFilledMultiColor(ImVec2(c0.x + Theme::px(1.0f), c0.y + Theme::px(1.0f)),
                                  ImVec2(c1.x - Theme::px(1.0f), c1.y - Theme::px(1.5f)), grey(top), grey(top), grey(bottom), grey(bottom));
    draw->AddLine(ImVec2(c0.x + r, c0.y + Theme::px(1.0f)), ImVec2(c1.x - r, c0.y + Theme::px(1.0f)), grey(black ? 96 : 252), Theme::px(1.0f));
    draw->AddRect(c0, c1, grey(black ? 0 : 90), r, Theme::px(1.0f));

    if (labelH > 0.0f)
        textCentered(ImVec2(pos.x, pos.y + size.y - labelH), ImVec2(pos.x + size.x, pos.y + size.y), label, Theme::px(10.5f),
                     Theme::ink(Theme::textAlpha));
    return tapped;
}

bool squareKey(const char* id, ImVec2 size, const char* label, bool lit, ImU32 text)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, size);
    const bool pressed = ImGui::IsItemActive();
    const bool tapped = ImGui::IsItemDeactivated() && ImGui::IsItemHovered() && isTap();
    const float r = Theme::px(3.0f);
    const float sink = pressed ? Theme::px(1.0f) : 0.0f;
    const ImVec2 c0(pos.x + Theme::px(1.0f), pos.y + Theme::px(1.0f) + sink), c1(pos.x + size.x - Theme::px(1.0f), pos.y + size.y - Theme::px(3.0f) + sink);
    draw->AddRectFilled(ImVec2(c0.x, c0.y + Theme::px(2.0f)), ImVec2(c1.x, c1.y + Theme::px(2.0f)), grey(0, 110), r);
    ImU32 top, bottom;
    if (lit) {   // lit from inside: orange, brightest in the middle
        top = IM_COL32(255, 214, 150, 255);
        bottom = IM_COL32(236, 132, 52, 255);
        draw->AddRectFilled(ImVec2(c0.x - Theme::px(2.0f), c0.y - Theme::px(2.0f)), ImVec2(c1.x + Theme::px(2.0f), c1.y + Theme::px(2.0f)),
                            IM_COL32(255, 150, 60, 70), r * 2.0f);
    } else {
        top = grey(pressed ? 170 : 206);
        bottom = grey(pressed ? 128 : 150);
    }
    draw->AddRectFilled(c0, c1, bottom, r);
    draw->AddRectFilledMultiColor(ImVec2(c0.x + Theme::px(1.0f), c0.y + Theme::px(1.0f)), ImVec2(c1.x - Theme::px(1.0f), c1.y - Theme::px(1.0f)),
                                  top, top, bottom, bottom);
    draw->AddRect(c0, c1, grey(40), r, Theme::px(1.0f));
    if (label && *label)
        textCentered(c0, c1, label, Theme::px(11.0f), text ? text : grey(lit ? 70 : 34));
    return tapped;
}

bool toggleSwitch(const char* id, ImVec2 size, const char* label, const char* const* names, int count, int* index)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, size);
    bool changed = false;
    if (ImGui::IsItemDeactivated() && ImGui::IsItemHovered() && isTap()) {
        *index = (*index + 1) % std::max(1, count);
        changed = true;
    }
    const int at = std::clamp(*index, 0, count - 1);

    const float labelH = Theme::px(14.0f);
    textCentered(pos, ImVec2(pos.x + size.x, pos.y + labelH), label, Theme::px(10.5f), Theme::ink(Theme::textAlpha));
    const float bodyH = size.y - labelH;
    const float nutR = std::min(bodyH * 0.24f, Theme::px(11.0f));
    const ImVec2 c(pos.x + size.x * 0.38f, pos.y + labelH + bodyH * 0.5f);

    // the hex nut and its washer, chrome
    draw->AddCircleFilled(c, nutR * 1.25f, grey(70), 24);
    ImVec2 hex[6];
    for (int k = 0; k < 6; ++k) {
        const float a = 3.14159265f / 3.0f * static_cast<float>(k) + 3.14159265f / 6.0f;
        hex[k] = ImVec2(c.x + std::cos(a) * nutR, c.y + std::sin(a) * nutR);
    }
    draw->AddConvexPolyFilled(hex, 6, grey(176));
    draw->AddPolyline(hex, 6, grey(90), Theme::px(1.0f), ImDrawFlags_Closed);
    draw->AddCircleFilled(c, nutR * 0.55f, grey(120), 18);

    // the bat lever: up, level or down, a chrome capsule ending in its ball
    const float reach = bodyH * 0.40f;
    const float dir = count == 2 ? (at == 0 ? -1.0f : 1.0f) : (at == 0 ? -1.0f : (at == 1 ? 0.0f : 1.0f));
    const ImVec2 tip(c.x, c.y + dir * reach);
    if (dir != 0.0f) {
        draw->AddLine(c, tip, grey(110), nutR * 0.62f);
        draw->AddLine(c, tip, grey(214), nutR * 0.32f);
        draw->AddCircleFilled(tip, nutR * 0.48f, grey(196), 16);
        draw->AddCircleFilled(ImVec2(tip.x - nutR * 0.14f, tip.y - nutR * 0.14f), nutR * 0.2f, grey(245), 10);
    } else {   // level: pointing at you, a ball over the nut
        draw->AddCircleFilled(c, nutR * 0.62f, grey(200), 16);
        draw->AddCircleFilled(ImVec2(c.x - nutR * 0.18f, c.y - nutR * 0.18f), nutR * 0.24f, grey(250), 10);
    }

    // each position's name beside it, the current one in full ink
    const float tx = c.x + nutR * 1.6f;
    for (int p = 0; p < count; ++p) {
        const float py = count == 2 ? (p == 0 ? c.y - reach : c.y + reach) : c.y + (static_cast<float>(p) - 1.0f) * reach;
        textLeft(ImVec2(tx, py - Theme::px(7.0f)), ImVec2(pos.x + size.x, py + Theme::px(7.0f)), names[p], Theme::px(10.0f),
                 Theme::ink(p == at ? Theme::textAlpha : Theme::labelAlpha * 0.7f));
    }
    return changed;
}

}  // namespace widgets
