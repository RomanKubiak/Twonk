#include "Hardware.hpp"

#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <cmath>

/// @file Hardware.cpp
/// @brief Lamps, keys, toggles and knobs as hardware has them.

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

bool squareKey(const char* id, ImVec2 size, const char* label, bool lit, ImU32 text, float fontSize)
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
        textCentered(c0, c1, label, Theme::px(fontSize), text ? text : grey(lit ? 70 : 34));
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

    // the toggle itself, thrown up, level or down
    const float reach = bodyH * 0.40f;
    const int dir = count == 2 ? (at == 0 ? -1 : 1) : (at == 0 ? -1 : (at == 1 ? 0 : 1));
    chromeToggle(draw, c, nutR, dir);

    // each position's name beside it, the current one in full ink
    const float tx = c.x + nutR * 1.6f;
    for (int p = 0; p < count; ++p) {
        const float py = count == 2 ? (p == 0 ? c.y - reach : c.y + reach) : c.y + (static_cast<float>(p) - 1.0f) * reach;
        textLeft(ImVec2(tx, py - Theme::px(7.0f)), ImVec2(pos.x + size.x, py + Theme::px(7.0f)), names[p], Theme::px(10.0f),
                 Theme::ink(p == at ? Theme::textAlpha : Theme::labelAlpha * 0.7f));
    }
    return changed;
}

void chromeToggle(ImDrawList* draw, ImVec2 c, float nutR, int dir)
{
    const float r = nutR;
    // the washer: a round chrome disc, darker at its rim, a shadow under it
    draw->AddCircleFilled(ImVec2(c.x + r * 0.08f, c.y + r * 0.12f), r * 1.32f, grey(0, 70), 32);
    draw->AddCircleFilled(c, r * 1.3f, grey(120), 32);
    draw->AddCircleFilled(ImVec2(c.x - r * 0.04f, c.y - r * 0.05f), r * 1.2f, grey(205), 32);
    // the hex nut, lit from the top left
    ImVec2 hex[6];
    for (int k = 0; k < 6; ++k) {
        const float a = 3.14159265f / 3.0f * static_cast<float>(k);
        hex[k] = ImVec2(c.x + std::cos(a) * r, c.y + std::sin(a) * r);
    }
    draw->AddConvexPolyFilled(hex, 6, grey(168));
    for (int k = 0; k < 6; ++k) {   // its faces: lighter toward the light
        const ImVec2 a = hex[k], b = hex[(k + 1) % 6];
        const float mid = 3.14159265f / 3.0f * (static_cast<float>(k) + 0.5f);
        const int shade = 150 + static_cast<int>(70.0f * (0.5f - 0.5f * std::cos(mid - 3.9f)));
        draw->AddTriangleFilled(a, b, ImVec2(c.x + (a.x + b.x - 2 * c.x) * 0.4f, c.y + (a.y + b.y - 2 * c.y) * 0.4f), grey(shade));
    }
    draw->AddPolyline(hex, 6, grey(100), std::max(1.0f, r * 0.05f), ImDrawFlags_Closed);
    // the bushing, and the hole the bat comes out of
    draw->AddCircleFilled(c, r * 0.66f, grey(214), 24);
    draw->AddCircle(c, r * 0.66f, grey(130), 24, std::max(1.0f, r * 0.05f));
    draw->AddCircleFilled(c, r * 0.4f, grey(36), 20);
    if (dir == 0) {   // standing at you: the ball over the hole
        draw->AddCircleFilled(c, r * 0.58f, grey(150), 24);
        draw->AddCircleFilled(ImVec2(c.x - r * 0.06f, c.y - r * 0.06f), r * 0.48f, grey(200), 24);
        draw->AddCircleFilled(ImVec2(c.x - r * 0.16f, c.y - r * 0.18f), r * 0.2f, grey(250), 14);
        return;
    }
    // the bat: a stem flaring from the hole toward its ball, and the ball, thrown up or down
    const float d = static_cast<float>(dir);
    const float len = r * 1.25f;
    const ImVec2 tip(c.x, c.y + d * len);
    const float w0 = r * 0.2f, w1 = r * 0.34f;   // half-widths at the hole and under the ball
    draw->AddQuadFilled(ImVec2(c.x - w0 + r * 0.12f, c.y + r * 0.14f), ImVec2(c.x + w0 + r * 0.12f, c.y + r * 0.14f),
                        ImVec2(tip.x + w1 + r * 0.12f, tip.y + r * 0.14f), ImVec2(tip.x - w1 + r * 0.12f, tip.y + r * 0.14f), grey(0, 70));   // its shadow
    draw->AddQuadFilled(ImVec2(c.x - w0, c.y), ImVec2(c.x + w0, c.y), ImVec2(tip.x + w1, tip.y), ImVec2(tip.x - w1, tip.y), grey(110));
    draw->AddQuadFilled(ImVec2(c.x - w0 * 0.6f, c.y), ImVec2(c.x + w0 * 0.2f, c.y), ImVec2(tip.x + w1 * 0.2f, tip.y), ImVec2(tip.x - w1 * 0.6f, tip.y), grey(190));
    draw->AddLine(ImVec2(c.x - w0 * 0.2f, c.y), ImVec2(tip.x - w1 * 0.25f, tip.y), grey(245), std::max(1.0f, r * 0.08f));   // the shine down it
    // the ball: chrome, darker round its edge, the light caught at the top left
    const float br = r * 0.58f;
    draw->AddCircleFilled(ImVec2(tip.x + r * 0.1f, tip.y + r * 0.14f), br, grey(0, 80), 24);
    draw->AddCircleFilled(tip, br, grey(120), 24);
    draw->AddCircleFilled(ImVec2(tip.x - br * 0.08f, tip.y - br * 0.08f), br * 0.84f, grey(175), 24);
    draw->AddCircleFilled(ImVec2(tip.x - br * 0.16f, tip.y - br * 0.18f), br * 0.56f, grey(215), 20);
    draw->AddCircleFilled(ImVec2(tip.x - br * 0.3f, tip.y - br * 0.34f), br * 0.24f, grey(252), 14);
}

void flutedKnob(ImDrawList* draw, ImVec2 c, float r, float t, bool big)
{
    // the shadow, then the skirt: black, eight scallops round it, its sides catching a little light
    draw->AddCircleFilled(ImVec2(c.x + r * 0.12f, c.y + r * 0.16f), r * 1.04f, grey(0, 80), 40);
    constexpr int n = 64;
    ImVec2 rim[n];
    for (int k = 0; k < n; ++k) {
        const float a = 6.2831853f * static_cast<float>(k) / n;
        const float scallop = 1.0f - 0.07f * (0.5f + 0.5f * std::cos(8.0f * a));   // the flutes dip in
        rim[k] = ImVec2(c.x + std::cos(a) * r * scallop, c.y + std::sin(a) * r * scallop);
    }
    draw->AddConvexPolyFilled(rim, n, grey(16));
    for (int f = 0; f < 8; ++f) {   // each flute's lit edge
        const float a = 6.2831853f * (static_cast<float>(f) + 0.5f) / 8.0f;
        const float lit = 0.5f + 0.5f * std::cos(a - 3.9f);   // the top left brighter
        draw->AddLine(ImVec2(c.x + std::cos(a) * r * 0.74f, c.y + std::sin(a) * r * 0.74f),
                      ImVec2(c.x + std::cos(a) * r * 0.97f, c.y + std::sin(a) * r * 0.97f), grey(26 + static_cast<int>(30.0f * lit)),
                      std::max(1.0f, r * 0.07f));
    }
    draw->AddPolyline(rim, n, grey(60), std::max(1.0f, r * 0.04f), ImDrawFlags_Closed);
    // the cap: brushed aluminium, a cone of light across it (brighter at two opposite angles)
    const float cap = r * (big ? 0.8f : 0.66f);
    draw->AddCircleFilled(c, cap * 1.06f, grey(10), 32);
    // brushed: a plain disc with the light caught in two opposite wedges and shade in the other two
    draw->AddCircleFilled(c, cap, grey(176), 40);
    const auto wedge = [&](float mid, float half, ImU32 col) {
        draw->PathLineTo(c);
        draw->PathArcTo(c, cap * 0.98f, mid - half, mid + half, 14);
        draw->PathFillConvex(col);
    };
    wedge(-2.4f, 0.55f, grey(235, 150));
    wedge(0.74f, 0.55f, grey(235, 110));
    wedge(-0.83f, 0.5f, grey(110, 70));
    wedge(2.31f, 0.5f, grey(110, 70));
    draw->AddCircle(c, cap, grey(120), 40, std::max(1.0f, r * 0.04f));
    if (big) for (int i = 1; i < 5; ++i) draw->AddCircle(c, cap * static_cast<float>(i) / 5.0f, grey(255, 28), 32, 1.0f);
    // the white dot on the skirt's rim, where it points
    const float ang = (-135.0f + 270.0f * std::clamp(t, 0.0f, 1.0f)) * 3.14159265f / 180.0f - 1.5707963f;
    const ImVec2 dot(c.x + std::cos(ang) * (cap + (r - cap) * 0.5f), c.y + std::sin(ang) * (cap + (r - cap) * 0.5f));
    draw->AddCircleFilled(dot, std::max(1.5f, r * (big ? 0.07f : 0.1f)), grey(250), 12);
}

}  // namespace widgets
