#include "HexStep.hpp"

#include "UI/Theme.hpp"
#include "Common.hpp"

#include <algorithm>
#include <array>
#include <cmath>

/// @file HexStep.cpp
/// @brief The step hexagon drawn.

namespace {

constexpr int maxPieces = 16;

/// @brief Centres of a honeycomb of unit pointy-top hexagons (circumradius 1), nearest to the
///        middle first, so any prefix of N cells is a compact cluster: 1 = one cell, 2 = a pair,
///        3 = a triangle, 7 = a flower, 16 = a flower plus most of the next ring.
const std::array<ImVec2, maxPieces>& honeycomb()
{
    static const std::array<ImVec2, maxPieces> cells = [] {
        struct Cell { float x, y, distance, angle; };
        std::array<Cell, 19> all{};
        int count = 0;
        const float spacing = std::sqrt(3.0f);  // centre distance of touching pointy-top cells
        for (int q = -2; q <= 2; ++q) {
            for (int r = -2; r <= 2; ++r) {
                const int s = -q - r;
                if (std::abs(s) > 2)
                    continue;
                // axial -> pixel for pointy-top hexagons (rows are horizontal)
                const float x = spacing * (static_cast<float>(q) + static_cast<float>(r) * 0.5f);
                const float y = 1.5f * static_cast<float>(r);
                // start the ring order at the left and go clockwise, so pairs sit side by side
                float angle = std::atan2(y, x) + 3.14159265f;
                if (angle >= 6.2831853f - 1e-4f)
                    angle = 0.0f;
                all[static_cast<std::size_t>(count++)] = {x, y, std::sqrt(x * x + y * y), angle};
            }
        }
        std::sort(all.begin(), all.begin() + count, [](const Cell& a, const Cell& b) {
            if (std::fabs(a.distance - b.distance) > 1e-3f)
                return a.distance < b.distance;
            return a.angle < b.angle;
        });
        std::array<ImVec2, maxPieces> out{};
        for (int i = 0; i < maxPieces; ++i)
            out[static_cast<std::size_t>(i)] = ImVec2(all[static_cast<std::size_t>(i)].x, all[static_cast<std::size_t>(i)].y);
        return out;
    }();
    return cells;
}

}  // namespace

namespace widgets {

void drawStep(ImVec2 center, float radius, const StepLook& look, bool held)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const float level = std::clamp(look.level, 0.0f, 1.0f);
    const ImU32 white = IM_COL32_WHITE;
    const ImU32 restOff = look.grouped ? look.colors.offAlt : look.colors.off;
    const ImU32 restOn = Theme::mix(restOff, look.colors.on, 0.35f + 0.65f * level);  // quieter = closer to off

    ImU32 onFill = held ? Theme::mix(restOn, white, 0.4f) : restOn;
    if (look.playhead && look.on)
        onFill = look.colors.playhead;
    const ImU32 offFill = held ? Theme::mix(restOff, white, 0.3f) : restOff;

    ImVec2 points[6];
    detail::hexPoints(center, radius, points);
    const int pieces = std::clamp(look.pieces, 1, maxPieces);
    if (pieces == 1) {
        drawList->AddConvexPolyFilled(points, 6, look.on ? onFill : offFill);
    } else {
        // Ratcheted: the cell is the "off" backdrop and the sub-hits are small hexagons inside it,
        // filled like an active step (or outlined faintly while the step is off).
        drawList->AddConvexPolyFilled(points, 6, offFill);
        const std::array<ImVec2, maxPieces>& cells = honeycomb();
        ImVec2 mid(0.0f, 0.0f);
        for (int i = 0; i < pieces; ++i) {
            mid.x += cells[static_cast<std::size_t>(i)].x;
            mid.y += cells[static_cast<std::size_t>(i)].y;
        }
        mid.x /= static_cast<float>(pieces);
        mid.y /= static_cast<float>(pieces);
        float extent = 0.0f;  // farthest cell edge from the cluster middle, in unit cells
        for (int i = 0; i < pieces; ++i) {
            const float dx = cells[static_cast<std::size_t>(i)].x - mid.x;
            const float dy = cells[static_cast<std::size_t>(i)].y - mid.y;
            extent = std::max(extent, std::sqrt(dx * dx + dy * dy) + 1.0f);
        }
        const float scale = radius * 0.84f / extent;  // fit inside the hexagon's inscribed circle
        for (int i = 0; i < pieces; ++i) {
            const ImVec2 c(center.x + (cells[static_cast<std::size_t>(i)].x - mid.x) * scale,
                           center.y + (cells[static_cast<std::size_t>(i)].y - mid.y) * scale);
            ImVec2 piece[6];
            detail::hexPoints(c, scale * 0.86f, piece);
            if (look.on)
                drawList->AddConvexPolyFilled(piece, 6, onFill);
            else
                drawList->AddPolyline(piece, 6, Theme::mix(restOff, look.colors.on, 0.6f), Theme::px(1.0f), ImDrawFlags_Closed);
        }
    }

    if (look.tweaked) {
        // small mark at the top corner: the step has its own pitch/filter/decay/level
        hexMarker(ImVec2(center.x, center.y - radius * 0.62f), radius * 0.16f, look.on && pieces == 1 ? look.colors.mark : look.colors.playhead);
    }
    if (look.playhead)
        drawList->AddPolyline(points, 6, look.colors.playhead, Theme::px(2.5f), ImDrawFlags_Closed);
    else if (look.selected)
        drawList->AddPolyline(points, 6, Theme::accent(Theme::enabledAlpha), Theme::px(2.0f), ImDrawFlags_Closed);
}

bool hexStep(const char* id, ImVec2 size, const StepLook& look)
{
    const detail::Touch touch = detail::touchItem(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    drawStep(ImVec2((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f), hexRadius(size), look, touch.held);
    return touch.tapped;
}

}  // namespace widgets
