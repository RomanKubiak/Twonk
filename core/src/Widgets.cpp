#include "Widgets.hpp"

#include "Theme.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace {

constexpr float tapSlop = 14.0f;
constexpr float rounding = 7.0f;
constexpr float sqrt3 = 1.7320508f;

struct Touch {
    bool tapped;
    bool held;
};

Touch touchItem(const char* id, ImVec2 size)
{
    const bool pressed = ImGui::InvisibleButton(id, size);
    const bool tap = Widgets::isTap();
    return {pressed && tap, ImGui::IsItemActive() && tap};
}

void hexPoints(ImVec2 center, float radius, ImVec2* points)
{
    // pointy-top hexagon
    for (int i = 0; i < 6; ++i) {
        const float angle = (static_cast<float>(i) + 0.5f) * 3.14159265f / 3.0f;
        points[i] = ImVec2(center.x + radius * std::cos(angle), center.y + radius * std::sin(angle));
    }
}

}

bool Widgets::isTap()
{
    const float slop = Theme::px(tapSlop);
    return ImGui::GetIO().MouseDragMaxDistanceSqr[ImGuiMouseButton_Left] <= slop * slop;
}

bool Widgets::button(const char* id, const char* label, ImVec2 size, bool enabled, bool disabled)
{
    if (disabled)
        ImGui::BeginDisabled();
    const Touch touch = touchItem(id, size);
    if (disabled)
        ImGui::EndDisabled();

    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    float alpha = enabled ? Theme::enabledAlpha : Theme::idleAlpha;
    if (touch.held)
        alpha = enabled ? Theme::enabledAlpha * 0.75f : Theme::touchedAlpha;
    if (disabled)
        alpha = Theme::idleAlpha * 0.5f;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRectFilled(min, max, Theme::ink(alpha), Theme::px(rounding));
    const ImU32 textColor = disabled ? Theme::ink(Theme::labelAlpha * 0.5f)
                          : (enabled || touch.held) ? Theme::onEnabled()
                                                    : Theme::ink(Theme::textAlpha);
    textCentered(min, max, label, ImGui::GetFontSize(), textColor);
    return touch.tapped && !disabled;
}

bool Widgets::iconButton(const char* id, Icon icon, ImVec2 size, bool enabled)
{
    const Touch touch = touchItem(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    float alpha = enabled ? Theme::enabledAlpha : Theme::idleAlpha;
    if (touch.held)
        alpha = enabled ? Theme::enabledAlpha * 0.75f : Theme::touchedAlpha;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRectFilled(min, max, Theme::ink(alpha), Theme::px(rounding));

    const ImU32 color = (enabled || touch.held) ? Theme::onEnabled() : Theme::ink(Theme::textAlpha);
    const ImVec2 center((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
    const float half = std::min(size.x, size.y) * 0.22f;
    switch (icon) {
    case Icon::play:
        drawList->AddTriangleFilled(ImVec2(center.x - half * 0.8f, center.y - half),
                                    ImVec2(center.x - half * 0.8f, center.y + half),
                                    ImVec2(center.x + half * 1.0f, center.y), color);
        break;
    case Icon::pause:
        drawList->AddRectFilled(ImVec2(center.x - half * 0.8f, center.y - half),
                                ImVec2(center.x - half * 0.25f, center.y + half), color);
        drawList->AddRectFilled(ImVec2(center.x + half * 0.25f, center.y - half),
                                ImVec2(center.x + half * 0.8f, center.y + half), color);
        break;
    case Icon::stop:
        drawList->AddRectFilled(ImVec2(center.x - half * 0.85f, center.y - half * 0.85f),
                                ImVec2(center.x + half * 0.85f, center.y + half * 0.85f), color);
        break;
    }
    return touch.tapped;
}

bool Widgets::hexStep(const char* id, ImVec2 size, bool on, bool playhead, bool grouped)
{
    const Touch touch = touchItem(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const ImVec2 center((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
    const float radius = hexRadius(size);

    float alpha = on ? Theme::enabledAlpha : (grouped ? Theme::groupAlpha : Theme::idleAlpha);
    if (touch.held)
        alpha = on ? Theme::enabledAlpha * 0.6f : Theme::touchedAlpha;
    ImU32 fill = Theme::ink(alpha);
    if (playhead && on)
        fill = Theme::accent(Theme::enabledAlpha);

    ImVec2 points[6];
    hexPoints(center, radius, points);
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddConvexPolyFilled(points, 6, fill);
    if (playhead)
        drawList->AddPolyline(points, 6, Theme::accent(Theme::enabledAlpha), Theme::px(2.5f), ImDrawFlags_Closed);
    return touch.tapped;
}

bool Widgets::hexOptions(const char* id, ImVec2 size, bool open, const char* label, bool flagged)
{
    const Touch touch = touchItem(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const ImVec2 center((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
    const float radius = hexRadius(size);

    // the track's options: an outlined hexagon, solid while its panel is open
    ImVec2 points[6];
    hexPoints(center, radius, points);
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    if (open || touch.held) {
        drawList->AddConvexPolyFilled(points, 6, Theme::ink(open ? Theme::enabledAlpha : Theme::touchedAlpha));
    } else {
        hexPoints(center, radius - Theme::px(1.5f), points);
        drawList->AddPolyline(points, 6, Theme::ink(Theme::textAlpha * 0.8f), Theme::px(3.0f), ImDrawFlags_Closed);
    }
    const ImU32 labelColor = (open || touch.held) ? Theme::onEnabled() : Theme::ink(Theme::textAlpha);
    textCentered(min, max, label, Theme::px(15.0f), labelColor);
    if (flagged)
        hexMarker(ImVec2(center.x, center.y + radius * 0.58f), radius * 0.16f, Theme::accent(Theme::enabledAlpha));
    return touch.tapped;
}

float Widgets::hexRadius(ImVec2 size)
{
    // pointy-top: width = sqrt(3) * r, height = 2 * r; a small gap to the neighbours
    return std::min(size.x / sqrt3, size.y * 0.5f) * 0.94f;
}

void Widgets::hexMarker(ImVec2 center, float radius, ImU32 fill)
{
    ImVec2 points[6];
    hexPoints(center, radius, points);
    ImGui::GetWindowDrawList()->AddConvexPolyFilled(points, 6, fill);
}

int Widgets::stepper(const char* id, const char* value, ImVec2 size)
{
    ImGui::PushID(id);
    int delta = 0;
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float buttonWidth = size.y;

    if (button("minus", "-", ImVec2(buttonWidth, size.y)))
        delta = -1;
    ImGui::SameLine(0.0f, 0.0f);
    const ImVec2 middleMin = ImGui::GetCursorScreenPos();
    const ImVec2 middleSize(size.x - 2.0f * buttonWidth, size.y);
    ImGui::Dummy(middleSize);
    ImGui::SameLine(0.0f, 0.0f);
    if (button("plus", "+", ImVec2(buttonWidth, size.y)))
        delta = 1;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRect(start, ImVec2(start.x + size.x, start.y + size.y), Theme::ink(Theme::groupAlpha),
                      Theme::px(rounding));
    textCentered(middleMin, ImVec2(middleMin.x + middleSize.x, middleMin.y + middleSize.y), value,
                 ImGui::GetFontSize(), Theme::ink(Theme::textAlpha));
    ImGui::PopID();
    return delta;
}

ImVec2 Widgets::textSize(const char* text, float fontSize)
{
    return ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text);
}

void Widgets::text(ImVec2 pos, const char* text, float fontSize, ImU32 color)
{
    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), fontSize, pos, color, text);
}

void Widgets::textCentered(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color)
{
    const ImVec2 size = textSize(text, fontSize);
    Widgets::text(ImVec2(std::floor((min.x + max.x - size.x) * 0.5f), std::floor((min.y + max.y - size.y) * 0.5f)),
                  text, fontSize, color);
}

void Widgets::textLeft(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color)
{
    const ImVec2 size = textSize(text, fontSize);
    Widgets::text(ImVec2(min.x, std::floor((min.y + max.y - size.y) * 0.5f)), text, fontSize, color);
}
