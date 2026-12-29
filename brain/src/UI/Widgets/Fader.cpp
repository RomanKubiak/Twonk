#include "Fader.hpp"
#include "Touch.hpp"

#include "UI/Theme.hpp"
#include "Common.hpp"
#include "Text.hpp"
#include "imgui_internal.h"

#include <algorithm>

/// @file Fader.cpp
/// @brief The fader, its meter and its cap.

namespace widgets {

void faderCap(ImDrawList* d, ImVec2 c0, ImVec2 c1, ImU32 colour, bool held)
{
    const float w = c1.x - c0.x, h = c1.y - c0.y;
    const float r = std::min(w, h) * 0.16f;
    const ImU32 base = held ? Theme::mix(colour, IM_COL32(255, 255, 255, 255), 0.12f) : colour;
    const ImU32 hi = Theme::mix(base, IM_COL32(255, 255, 255, 255), 0.42f);
    const ImU32 lo = Theme::mix(base, IM_COL32(0, 0, 0, 255), 0.42f);
    const ImU32 deep = Theme::mix(base, IM_COL32(0, 0, 0, 255), 0.62f);
    const float midY = c0.y + h * 0.5f;
    d->AddRectFilled(ImVec2(c0.x + Theme::px(1.0f), c0.y + Theme::px(3.0f)), ImVec2(c1.x + Theme::px(2.0f), c1.y + Theme::px(5.0f)), IM_COL32(0, 0, 0, 110), r);
    const auto shaded = [&](ImVec2 p0, ImVec2 p1, ImDrawFlags corners, ImU32 from, ImU32 to) {
        const int v = d->VtxBuffer.Size;
        d->AddRectFilled(p0, p1, IM_COL32_WHITE, r, corners);
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(d, v, d->VtxBuffer.Size, ImVec2(p0.x, p0.y), ImVec2(p0.x, p1.y), from, to);
    };
    // the back half rises to the ridges; the front curves away from the light
    shaded(c0, ImVec2(c1.x, midY), ImDrawFlags_RoundCornersTop, hi, base);
    shaded(ImVec2(c0.x, midY), c1, ImDrawFlags_RoundCornersBottom, base, lo);
    const float ridge0 = c0.y + h * 0.09f, ridge1 = midY - h * 0.07f;
    const int ridges = std::clamp(static_cast<int>((ridge1 - ridge0) / Theme::px(3.5f)), 2, 5);
    for (int g = 0; g < ridges; ++g) {
        const float gy = ridge0 + (ridge1 - ridge0) * (static_cast<float>(g) + 0.5f) / static_cast<float>(ridges);
        d->AddLine(ImVec2(c0.x + Theme::px(2.0f), gy), ImVec2(c1.x - Theme::px(2.0f), gy), deep, Theme::px(1.2f));
        d->AddLine(ImVec2(c0.x + Theme::px(2.0f), gy + Theme::px(1.2f)), ImVec2(c1.x - Theme::px(2.0f), gy + Theme::px(1.2f)),
                   Theme::mix(hi, IM_COL32(255, 255, 255, 255), 0.3f), Theme::px(1.0f));
    }
    // the shine along the front's curve
    d->AddRectFilled(ImVec2(c0.x + Theme::px(2.0f), midY + h * 0.10f), ImVec2(c1.x - Theme::px(2.0f), midY + h * 0.18f), IM_COL32(255, 255, 255, 46), r * 0.5f);
    // the sides, rounder and darker
    d->AddRectFilledMultiColor(ImVec2(c0.x, c0.y + r), ImVec2(c0.x + w * 0.14f, c1.y - r), IM_COL32(0, 0, 0, 70), IM_COL32(0, 0, 0, 0),
                               IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 70));
    d->AddRectFilledMultiColor(ImVec2(c1.x - w * 0.14f, c0.y + r), ImVec2(c1.x, c1.y - r), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 70),
                               IM_COL32(0, 0, 0, 70), IM_COL32(0, 0, 0, 0));
    // the white line across the middle, to read it by
    const float line = std::max(Theme::px(2.0f), h * 0.07f);
    d->AddRectFilled(ImVec2(c0.x, midY - line * 0.5f), ImVec2(c1.x, midY + line * 0.5f), IM_COL32(244, 244, 238, 255));
    d->AddLine(ImVec2(c0.x, midY + line * 0.5f), ImVec2(c1.x, midY + line * 0.5f), IM_COL32(0, 0, 0, 60), 1.0f);
    d->AddLine(ImVec2(c0.x + r, c0.y + Theme::px(0.8f)), ImVec2(c1.x - r, c0.y + Theme::px(0.8f)), IM_COL32(255, 255, 255, 140), Theme::px(1.0f));
    d->AddRect(c0, c1, deep, r, Theme::px(1.0f));
}

bool fader(const char* id, ImVec2 size, float* value01, const FaderLook& look)
{
    ImGui::InvisibleButton(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const bool active = ImGui::IsItemActive();

    // the value when the finger went down
    ImGuiStorage* storage = ImGui::GetStateStorage();
    const ImGuiID startKey = ImGui::GetItemID();
    if (ImGui::IsItemActivated())
        storage->SetFloat(startKey, *value01);
    bool moved = false;
    if (const touch::Finger* finger = touch::drag()) {   // a second finger: from where it went down
        const float from = *touch::kept(*finger, *value01);
        *value01 = std::clamp(from - (finger->pos.y - finger->start.y) / std::max(1.0f, size.y), 0.0f, 1.0f);
        moved = true;
    } else if (active && !isTap()) {
        const float dy = ImGui::GetIO().MousePos.y - ImGui::GetIO().MouseClickedPos[ImGuiMouseButton_Left].y;
        *value01 = std::clamp(storage->GetFloat(startKey) - dy / std::max(1.0f, size.y), 0.0f, 1.0f);
        moved = true;
    }

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const float h = size.y;
    auto yAt = [&](float t) { return max.y - std::clamp(t, 0.0f, 1.0f) * h; };

    if (look.thumb) {
        // the level fills the whole bar; the thumb rides on it at the fader's value
        drawList->AddRectFilled(min, max, Theme::ink(active ? Theme::idleAlpha * 1.8f : Theme::idleAlpha * 1.4f), Theme::px(3.0f));
        if (const FaderMeter* m = look.meter) {
            if (m->peak > 0.0f)
                drawList->AddRectFilled(ImVec2(min.x, yAt(m->peak)), max, Theme::mix(Theme::background(), m->color, 0.45f), Theme::px(3.0f));
            if (m->rms > 0.0f)
                drawList->AddRectFilled(ImVec2(min.x, yAt(m->rms)), max, m->color, Theme::px(3.0f));
            if (m->hold > 1e-4f)
                drawList->AddLine(ImVec2(min.x, yAt(m->hold)), ImVec2(max.x, yAt(m->hold)), Theme::ink(Theme::textAlpha), Theme::px(1.5f));
            if (m->clipped)
                drawList->AddRectFilled(min, ImVec2(max.x, min.y + Theme::px(5.0f)), IM_COL32(226, 40, 30, 255), Theme::px(2.0f));
        }
        if (look.mark >= 0.0f) {
            const float y = yAt(look.mark);
            drawList->AddLine(ImVec2(min.x, y), ImVec2(min.x + size.x * 0.25f, y), Theme::ink(Theme::labelAlpha), Theme::px(1.5f));
            drawList->AddLine(ImVec2(max.x - size.x * 0.25f, y), ImVec2(max.x, y), Theme::ink(Theme::labelAlpha), Theme::px(1.5f));
        }
        if (look.cap != 0) {   // a plastic cap, wider than the bar
            const float capW = size.x + Theme::px(8.0f);
            const float capH = std::max(Theme::px(28.0f), capW * 0.9f);
            const float cy = std::clamp(yAt(*value01), min.y + capH * 0.5f, max.y - capH * 0.5f);
            const float cx = (min.x + max.x) * 0.5f;
            faderCap(drawList, ImVec2(cx - capW * 0.5f, cy - capH * 0.5f), ImVec2(cx + capW * 0.5f, cy + capH * 0.5f), look.cap, active);
            return moved;
        }
        const float thumbH = Theme::px(16.0f);
        const float y = yAt(*value01);
        const float top = std::clamp(y - thumbH * 0.5f, min.y, max.y - thumbH);
        const ImVec2 t0(min.x - Theme::px(2.0f), top);
        const ImVec2 t1(max.x + Theme::px(2.0f), top + thumbH);
        drawList->AddRectFilled(t0, t1, Theme::background(), Theme::px(3.0f));
        drawList->AddRect(t0, t1, Theme::ink(active ? Theme::textAlpha : Theme::outlineAlpha * 1.6f), Theme::px(3.0f), Theme::px(1.5f));
        drawList->AddLine(ImVec2(t0.x + Theme::px(4.0f), top + thumbH * 0.5f), ImVec2(t1.x - Theme::px(4.0f), top + thumbH * 0.5f),
                          Theme::ink(Theme::textAlpha), Theme::px(2.0f));
        return moved;
    }

    // with a meter the fill stays neutral, so the coloured level reads on top of it
    const ImU32 fill = look.meter ? Theme::ink(active ? Theme::touchedAlpha * 0.4f : Theme::groupAlpha * 0.6f)
                                  : Theme::accent(active ? Theme::enabledAlpha : Theme::enabledAlpha * 0.75f);
    drawList->AddRectFilled(min, max, Theme::ink(active ? Theme::idleAlpha * 1.8f : Theme::idleAlpha), Theme::px(detail::rounding * 0.6f));
    drawList->AddRectFilled(ImVec2(min.x, yAt(*value01)), max, fill, Theme::px(detail::rounding * 0.6f));

    if (const FaderMeter* m = look.meter) {
        // the level runs up the middle of the bar, leaving the fader's fill visible on both sides
        const float inset = size.x * 0.22f;
        const float x0 = min.x + inset;
        const float x1 = max.x - inset;
        drawList->AddRectFilled(ImVec2(x0, yAt(m->peak)), ImVec2(x1, max.y), Theme::mix(Theme::background(), m->color, 0.45f));
        drawList->AddRectFilled(ImVec2(x0, yAt(m->rms)), ImVec2(x1, max.y), m->color);
        if (m->hold > 1e-4f)
            drawList->AddLine(ImVec2(x0, yAt(m->hold)), ImVec2(x1, yAt(m->hold)), Theme::ink(Theme::textAlpha), Theme::px(1.5f));
        if (m->clipped)
            drawList->AddRectFilled(min, ImVec2(max.x, min.y + Theme::px(5.0f)), IM_COL32(226, 40, 30, 255), Theme::px(2.0f));
    }
    if (look.mark >= 0.0f) {
        const float y = yAt(look.mark);
        drawList->AddLine(ImVec2(min.x, y), ImVec2(min.x + size.x * 0.18f, y), Theme::ink(Theme::labelAlpha), Theme::px(1.5f));
        drawList->AddLine(ImVec2(max.x - size.x * 0.18f, y), ImVec2(max.x, y), Theme::ink(Theme::labelAlpha), Theme::px(1.5f));
    }

    // the value line, across the full width
    const float edge = Theme::px(2.5f);
    const float y = std::clamp(yAt(*value01), min.y + edge * 0.5f, max.y - edge * 0.5f);
    drawList->AddLine(ImVec2(min.x, y), ImVec2(max.x, y), Theme::ink(Theme::textAlpha), edge);

    // the readout rides just under the value line, or just over it near the bottom
    if (look.text) {
        const float textH = Theme::px(16.0f);
        const float top = y + textH + Theme::px(4.0f) <= max.y ? y + Theme::px(3.0f) : y - textH - Theme::px(3.0f);
        textCentered(ImVec2(min.x, top), ImVec2(max.x, top + textH), look.text, Theme::px(12.0f), Theme::ink(Theme::textAlpha));
    }
    return moved;
}

}  // namespace widgets
