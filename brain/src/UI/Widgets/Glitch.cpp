#include "Glitch.hpp"

#include "UI/Theme.hpp"
#include "Text.hpp"

#include <algorithm>
#include <cstdint>

/// @file Glitch.cpp
/// @brief The glitch look drawn.

namespace widgets::glitch {

ImU32 alpha(ImU32 colour, float a)
{
    return (colour & ~IM_COL32_A_MASK) | (static_cast<ImU32>(std::clamp(a, 0.0f, 1.0f) * 255.0f) << IM_COL32_A_SHIFT);
}

ImVec4 inkColour() { return ImVec4(0.62f, 0.95f, 1.0f, 1.0f); }
ImVec4 plateColour() { return ImGui::ColorConvertU32ToFloat4(plate); }

float noise(int a, int b)
{
    std::uint32_t h = static_cast<std::uint32_t>(a) * 374761393u + static_cast<std::uint32_t>(b) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
}

void scanlines(ImDrawList* d, ImVec2 min, ImVec2 max, float strength)
{
    const float step = std::max(2.0f, Theme::px(3.0f));
    const ImU32 line = IM_COL32(0, 0, 0, static_cast<int>(70.0f * std::clamp(strength, 0.0f, 1.0f)));
    for (float y = min.y + step * 0.5f; y < max.y; y += step)
        d->AddLine(ImVec2(min.x, y), ImVec2(max.x, y), line, 1.0f);
}

void tears(ImDrawList* d, ImVec2 min, ImVec2 max, float amount, ImU32 colour, int seed)
{
    if (amount <= 0.0f) return;
    const int t = static_cast<int>(ImGui::GetTime() * 15.0);
    const float h = max.y - min.y, w = max.x - min.x;
    const int bands = 1 + static_cast<int>(amount * 4.0f);
    for (int b = 0; b < bands; ++b) {
        if (noise(t + b * 31, seed) > 0.35f + 0.5f * amount) continue;
        const float y = min.y + noise(t, b * 7 + seed) * h;
        const float bh = Theme::px(2.0f) + noise(b, t + seed) * Theme::px(9.0f) * amount;
        const float shift = (noise(t + 3, b + seed) - 0.5f) * w * 0.12f * amount;
        const float x0 = min.x + std::max(0.0f, shift), x1 = max.x + std::min(0.0f, shift);
        const float y1 = std::min(max.y, y + bh);
        d->AddRectFilled(ImVec2(x0, y), ImVec2(x1, y1), alpha(colour, 0.10f + 0.12f * amount));
        d->AddLine(ImVec2(x0, y), ImVec2(x1, y), alpha(IM_COL32(255, 40, 90, 255), 0.35f * amount), 1.0f);
        d->AddLine(ImVec2(x0, y1), ImVec2(x1, y1), alpha(cyan, 0.35f * amount), 1.0f);
    }
}

void frame(ImDrawList* d, ImVec2 min, ImVec2 max, ImU32 colour, float rounding)
{
    const float g = Theme::px(2.0f);
    d->AddRect(ImVec2(min.x - g, min.y - g), ImVec2(max.x + g, max.y + g), alpha(colour, 0.18f), rounding + g, Theme::px(3.0f));
    d->AddRect(min, max, alpha(colour, 0.9f), rounding, Theme::px(1.5f));
}

void text(ImVec2 min, ImVec2 max, const char* label, float size, ImU32 colour, float split)
{
    const float s = Theme::px(1.2f) * split;
    textCentered(ImVec2(min.x - s, min.y), ImVec2(max.x - s, max.y), label, size, alpha(IM_COL32(255, 30, 90, 255), 0.55f));
    textCentered(ImVec2(min.x + s, min.y), ImVec2(max.x + s, max.y), label, size, alpha(cyan, 0.55f));
    textCentered(min, max, label, size, colour);
}

}  // namespace widgets::glitch
