#include "ThermalPicture.hpp"

#include <algorithm>

/// @file ThermalPicture.cpp
/// @brief The thermal camera's picture, drawn (ThermalPicture.hpp).

namespace thermal {

ImU32 colour(float c, float low, float high)
{
    static constexpr float stops[6][3] = {{4, 4, 18}, {66, 10, 104}, {147, 38, 103}, {221, 81, 58}, {252, 165, 10}, {252, 255, 190}};
    const float at = std::clamp((c - low) / std::max(0.1f, high - low), 0.0f, 1.0f) * 5.0f;
    const int i = std::min(4, static_cast<int>(at));
    const float f = at - static_cast<float>(i);
    const auto part = [&](int k) { return static_cast<int>(stops[i][k] + (stops[i + 1][k] - stops[i][k]) * f); };
    return IM_COL32(part(0), part(1), part(2), 255);
}

void range(const ThermalPartials::Picture& p, float& low, float& high)
{
    low = *std::min_element(p.begin(), p.end());
    high = std::max(low + 4.0f, *std::max_element(p.begin(), p.end()));
}

void draw(const ThermalPartials::Picture& p, ImVec2 pos, float side)
{
    float low, high;
    range(p, low, high);
    constexpr int n = ThermalPartials::side;
    const auto at = [&](int x, int y) { return colour(p[static_cast<std::size_t>(y * n + x)], low, high); };
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cell = side / static_cast<float>(n - 1);   // a pixel on each corner
    for (int y = 0; y + 1 < n; ++y)
        for (int x = 0; x + 1 < n; ++x)
            dl->AddRectFilledMultiColor(ImVec2(pos.x + cell * static_cast<float>(x), pos.y + cell * static_cast<float>(y)),
                                        ImVec2(pos.x + cell * static_cast<float>(x + 1), pos.y + cell * static_cast<float>(y + 1)),
                                        at(x, y), at(x + 1, y), at(x + 1, y + 1), at(x, y + 1));
}

}  // namespace thermal
