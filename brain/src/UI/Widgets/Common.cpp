#include "Common.hpp"

#include "UI/Theme.hpp"

#include <algorithm>
#include <cmath>

/// @file Common.cpp
/// @brief What the widgets share: bars, taps, hexagons.

namespace {
constexpr float tapSlop = 14.0f;
constexpr float sqrt3 = 1.7320508f;
}

namespace widgets {

void detail::drawBar(ImVec2 min, ImVec2 max, bool vertical, float from, float to, ImU32 fill, bool active)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const float r = Theme::px(rounding * 0.6f);
    drawList->AddRectFilled(min, max, Theme::ink(active ? Theme::idleAlpha * 1.8f : Theme::idleAlpha), r);
    const float a = std::clamp(std::min(from, to), 0.0f, 1.0f);
    const float b = std::clamp(std::max(from, to), 0.0f, 1.0f);
    const float edge = Theme::px(2.0f);
    const ImU32 line = Theme::ink(Theme::textAlpha);
    if (vertical) {
        const float h = max.y - min.y;
        if (b > a)
            drawList->AddRectFilled(ImVec2(min.x, max.y - b * h), ImVec2(max.x, max.y - a * h), fill, r);
        const float y = std::clamp(max.y - std::clamp(to, 0.0f, 1.0f) * h, min.y + edge * 0.5f, max.y - edge * 0.5f);
        drawList->AddLine(ImVec2(min.x, y), ImVec2(max.x, y), line, edge);
    } else {
        const float w = max.x - min.x;
        if (b > a)
            drawList->AddRectFilled(ImVec2(min.x + a * w, min.y), ImVec2(min.x + b * w, max.y), fill, r);
        const float x = std::clamp(min.x + std::clamp(to, 0.0f, 1.0f) * w, min.x + edge * 0.5f, max.x - edge * 0.5f);
        drawList->AddLine(ImVec2(x, min.y), ImVec2(x, max.y), line, edge);
    }
}

bool isTap()
{
    const float slop = Theme::px(tapSlop);
    return ImGui::GetIO().MouseDragMaxDistanceSqr[ImGuiMouseButton_Left] <= slop * slop;
}

float hexRadius(ImVec2 size)
{
    // pointy-top: width = sqrt(3) * r, height = 2 * r; a small gap to the neighbours
    return std::min(size.x / sqrt3, size.y * 0.5f) * 0.94f;
}

void hexMarker(ImVec2 center, float radius, ImU32 fill)
{
    ImVec2 points[6];
    detail::hexPoints(center, radius, points);
    ImGui::GetWindowDrawList()->AddConvexPolyFilled(points, 6, fill);
}

ScrollStyle::ScrollStyle()
    : width(Theme::px(28.0f))
{
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, width);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, Theme::px(6.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, Theme::ink(Theme::idleAlpha * 0.6f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, Theme::ink(Theme::outlineAlpha));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, Theme::ink(Theme::touchedAlpha));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, Theme::ink(Theme::enabledAlpha));
}

ScrollStyle::~ScrollStyle()
{
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
}

namespace detail {

Touch touchItem(const char* id, ImVec2 size)
{
    const bool pressed = ImGui::InvisibleButton(id, size);
    const bool tap = isTap();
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

}  // namespace detail

}  // namespace widgets
