#include "Knob.hpp"
#include "Touch.hpp"

#include "UI/Theme.hpp"
#include "Text.hpp"
#include "imgui_internal.h"

#include <algorithm>
#include <cmath>
#include <vector>

/// @file Knob.cpp
/// @brief The knobs: how they turn, their bodies and scales.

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

/// @brief The name above, the value below - or, compact, the value in the name's place while
///        the knob is turned.
void caption(ImDrawList*, ImVec2 pos, ImVec2 size, float labelH, float textH, const char* label, const char* text,
             bool active, bool compact)
{
    if (compact) {
        textCentered(pos, ImVec2(pos.x + size.x, pos.y + labelH), active ? text : label, Theme::px(active ? 12.0f : 11.0f),
                     Theme::ink(active ? Theme::textAlpha : Theme::labelAlpha));
        return;
    }
    textCentered(pos, ImVec2(pos.x + size.x, pos.y + labelH), label, Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
    textCentered(ImVec2(pos.x, pos.y + size.y - textH), ImVec2(pos.x + size.x, pos.y + size.y), text, Theme::px(12.0f),
                 Theme::ink(Theme::textAlpha));
}

/// @brief A disc shaded by a straight gradient from @p lit (top left) to @p shade (bottom right)
///        - one circle where a stack of rings used to make the same light, at a tenth of the
///        vertices. @p aa off for one sitting inside another, whose edge nobody sees.
void litDisc(ImDrawList* draw, ImVec2 c, float r, ImU32 lit, ImU32 shade, bool aa = true)
{
    const ImDrawListFlags flags = draw->Flags;
    if (!aa)
        draw->Flags &= ~ImDrawListFlags_AntiAliasedFill;
    const int v0 = draw->VtxBuffer.Size;
    draw->AddCircleFilled(c, r, IM_COL32_WHITE, 0);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(draw, v0, draw->VtxBuffer.Size, ImVec2(c.x - r * 0.7f, c.y - r * 0.7f),
                                                  ImVec2(c.x + r * 0.7f, c.y + r * 0.7f), lit, shade);
    draw->Flags = flags;
}

/// @brief The knob as it stands still: its scale and its body, centred on (0, 0) - everything
///        but the pointer.
void drawBody(ImDrawList* draw, float radius, KnobStyle style, bool ticks, ImU32 ink)
{
    const ImVec2 centre(0.0f, 0.0f);
    if (style == KnobStyle::banded) {
        if (ticks) {   // the band, its ends square
            const float middle = radius * (1.06f + bandReach) * 0.5f;
            draw->PathArcTo(centre, middle, sweepStart - 0.12f, sweepStart + sweep + 0.12f, 48);
            draw->PathStroke(ink, radius * (bandReach - 1.06f));
        }
        for (int k = 4; k > 0; --k)   // the shadow it throws
            draw->AddCircleFilled(ImVec2(radius * 0.05f, radius * 0.10f), radius * (1.0f + 0.04f * static_cast<float>(k)), grey(0.0f, 0.10f), 0);
        litDisc(draw, centre, radius, grey(0.24f), grey(0.07f));
        for (int k = 0; k < 32; ++k) {
            const float a = 2.0f * pi * static_cast<float>(k) / 32.0f;
            draw->AddLine(ImVec2(std::cos(a) * radius * 0.88f, std::sin(a) * radius * 0.88f), ImVec2(std::cos(a) * radius * 0.99f, std::sin(a) * radius * 0.99f),
                          grey(0.30f), Theme::px(1.0f));
        }
        litDisc(draw, centre, radius * 0.80f, grey(0.22f), grey(0.12f));
        draw->AddCircle(centre, radius * 0.80f, grey(0.33f), 0, Theme::px(1.0f));
        return;
    }
    const bool console = style != KnobStyle::silver && style != KnobStyle::black && style != KnobStyle::evolver;
    // the scale: ticks around the sweep, in the panel's ink so it reads on either theme (a
    // console's is its dots instead)
    const float scaleR = radius + Theme::px(6.0f);
    for (int t = 0; t <= 10 && !console && ticks; ++t) {
        const float a = sweepStart + sweep * static_cast<float>(t) / 10.0f;
        const float inner = scaleR - Theme::px(t % 5 == 0 ? 4.0f : 2.5f);
        draw->AddLine(ImVec2(std::cos(a) * inner, std::sin(a) * inner), ImVec2(std::cos(a) * scaleR, std::sin(a) * scaleR),
                      Theme::ink(Theme::labelAlpha), Theme::px(1.3f));
    }
    const float capR = radius * 0.80f;
    if (console) {
        // a console knob: a dotted scale, a dark skirt, a coloured cap lit from above; the dots
        // are squares, which at two or three pixels nobody can tell from circles
        for (int t = 0; t <= 10 && ticks; ++t) {
            const float a = sweepStart + sweep * static_cast<float>(t) / 10.0f;
            const float r = radius + Theme::px(5.0f);
            const float h = Theme::px(t % 5 == 0 ? 1.6f : 1.1f);
            const ImVec2 d(std::cos(a) * r, std::sin(a) * r);
            draw->AddRectFilled(ImVec2(d.x - h, d.y - h), ImVec2(d.x + h, d.y + h), Theme::ink(Theme::labelAlpha));
        }
        ImU32 top, bottom;
        switch (style) {
            case KnobStyle::red: top = IM_COL32(214, 58, 52, 255); bottom = IM_COL32(120, 18, 20, 255); break;
            case KnobStyle::blue: top = IM_COL32(86, 136, 214, 255); bottom = IM_COL32(26, 62, 128, 255); break;
            case KnobStyle::green: top = IM_COL32(96, 176, 96, 255); bottom = IM_COL32(28, 92, 40, 255); break;
            case KnobStyle::brown: top = IM_COL32(176, 96, 52, 255); bottom = IM_COL32(96, 44, 20, 255); break;
            case KnobStyle::white: top = IM_COL32(246, 246, 246, 255); bottom = IM_COL32(170, 170, 172, 255); break;
            default: top = IM_COL32(70, 70, 72, 255); bottom = IM_COL32(16, 16, 18, 255); break;
        }
        draw->AddCircleFilled(ImVec2(0.0f, Theme::px(1.5f)), radius, grey(0.05f, 0.5f), 0);
        litDisc(draw, centre, radius, grey(0.28f), grey(0.12f));   // the skirt
        litDisc(draw, centre, capR, Theme::mix(bottom, top, 0.75f), Theme::mix(bottom, top, 0.15f));
        // the shine: a smaller disc toward the light, the cap's top colour at its brightest
        litDisc(draw, ImVec2(-capR * 0.10f, -capR * 0.14f), capR * 0.55f, top, Theme::mix(bottom, top, 0.6f), false);
        return;
    }
    if (style == KnobStyle::black || style == KnobStyle::evolver) {
        // the TD-3-MO's and the Evolver's: a black knurled body and a darker cap
        litDisc(draw, centre, radius, grey(0.12f), grey(0.04f));
        for (int k = 0; k < 28; ++k) {
            const float a = 2.0f * pi * static_cast<float>(k) / 28.0f;
            draw->AddLine(ImVec2(std::cos(a) * radius * 0.86f, std::sin(a) * radius * 0.86f), ImVec2(std::cos(a) * radius, std::sin(a) * radius),
                          grey(0.22f), Theme::px(1.0f));
        }
        litDisc(draw, centre, capR, grey(0.19f), grey(0.10f));
        draw->AddCircle(centre, capR, grey(0.28f), 0, Theme::px(1.0f));
        return;
    }
    // the 303's: a dark knurled rim, then a brushed silver cap lit from the top left
    litDisc(draw, centre, radius, grey(0.36f), grey(0.22f));
    for (int k = 0; k < 28; ++k) {   // the knurling
        const float a = 2.0f * pi * static_cast<float>(k) / 28.0f;
        draw->AddLine(ImVec2(std::cos(a) * radius * 0.86f, std::sin(a) * radius * 0.86f), ImVec2(std::cos(a) * radius, std::sin(a) * radius),
                      grey(0.55f), Theme::px(1.0f));
    }
    litDisc(draw, centre, capR, grey(0.86f), grey(0.62f));
    litDisc(draw, ImVec2(-capR * 0.14f, -capR * 0.14f), capR * 0.5f, grey(0.93f), grey(0.80f), false);
    draw->AddCircle(centre, capR, grey(0.45f), 0, Theme::px(1.0f));
}

/// @brief A knob's body as triangles, built once and copied into place every frame after.
///
/// The body is most of a knob's cost - up to a dozen shaded circles and the knurling, each
/// vertex a sine and a cosine - and none of it moves; a screen of knobs rebuilt it all sixty
/// times a second. It depends on the style, the size, the ink (the theme), the UI scale and
/// where the atlas keeps its white pixel, so those are the key.
struct Body {
    KnobStyle style;
    bool ticks;
    float radius;
    ImU32 ink;
    ImVec2 white;
    float scale;
    ImVector<ImDrawVert> vtx;
    ImVector<ImDrawIdx> idx;
};
std::vector<Body> bodies;

void cachedBody(ImDrawList* draw, ImVec2 centre, float radius, KnobStyle style, bool ticks, ImU32 ink = Theme::ink(Theme::labelAlpha))
{
    radius = std::round(radius * 2.0f) * 0.5f;   // to half a pixel, so a resize does not make hundreds
    const ImVec2 white = draw->_Data->TexUvWhitePixel;
    const float scale = Theme::px(1.0f);
    Body* found = nullptr;
    for (Body& b : bodies)
        if (b.style == style && b.ticks == ticks && b.radius == radius && b.ink == ink && b.white.x == white.x && b.white.y == white.y && b.scale == scale) {
            found = &b;
            break;
        }
    if (!found) {
        if (bodies.size() >= 128)   // a theme or scale change left old ones behind
            bodies.clear();
        ImDrawList build(draw->_Data);
        build._ResetForNewFrame();
        build.Flags = draw->Flags;
        build.PushClipRect(ImVec2(-4096.0f, -4096.0f), ImVec2(4096.0f, 4096.0f));
        build.PushTexture(draw->_TextureStack.back());
        drawBody(&build, radius, style, ticks, ink);
        bodies.push_back(Body{style, ticks, radius, ink, white, scale, build.VtxBuffer, build.IdxBuffer});
        found = &bodies.back();
    }
    const int nv = found->vtx.Size, ni = found->idx.Size;
    if (nv == 0)
        return;
    draw->PrimReserve(ni, nv);
    const unsigned int base = draw->_VtxCurrentIdx;
    ImDrawVert* v = draw->_VtxWritePtr;
    for (int i = 0; i < nv; ++i) {
        v[i] = found->vtx[i];
        v[i].pos.x += centre.x;
        v[i].pos.y += centre.y;
    }
    ImDrawIdx* ix = draw->_IdxWritePtr;
    for (int i = 0; i < ni; ++i)
        ix[i] = static_cast<ImDrawIdx>(base + found->idx[i]);
    draw->_VtxWritePtr += nv;
    draw->_IdxWritePtr += ni;
    draw->_VtxCurrentIdx += static_cast<unsigned int>(nv);
}

/// @brief What a finger does to a knob of @p size at the cursor: up turns it up, down turns it down.
struct Turn {
    bool changed, active;
};
Turn turn(const char* id, ImVec2 size, float radius, float* value)
{
    ImGui::PushID(id);
    ImGui::InvisibleButton("knob", size);
    bool changed = false;
    // The drag runs on its own unrounded value. A caller with a few positions (a 4-way switch)
    // rounds what it gets back; starting each frame from that rounded value lost every movement
    // short of a whole step, so the knob stuttered and never got to the next one.
    static ImGuiID dragId = 0;
    static float dragValue = 0.0f;
    if (ImGui::IsItemActivated()) dragId = ImGui::GetItemID(), dragValue = std::clamp(*value, 0.0f, 1.0f);
    if (ImGui::IsItemActive()) {
        const float dy = ImGui::GetIO().MouseDelta.y;
        if (dragId != ImGui::GetItemID()) dragId = ImGui::GetItemID(), dragValue = std::clamp(*value, 0.0f, 1.0f);
        if (dy != 0.0f) {
            const float travel = std::max(Theme::px(120.0f), radius * 6.0f);
            dragValue = std::clamp(dragValue - dy / travel, 0.0f, 1.0f);
            *value = dragValue;
            changed = true;
        }
    }
    const touch::Finger* finger = touch::drag();   // a second finger, as well as the first
    if (finger && finger->delta.y != 0.0f) {
        float* v = touch::kept(*finger, std::clamp(*value, 0.0f, 1.0f));
        const float travel = std::max(Theme::px(120.0f), radius * 6.0f);
        *v = std::clamp(*v - finger->delta.y / travel, 0.0f, 1.0f);
        *value = *v;
        changed = true;
    } else if (finger) {
        touch::kept(*finger, std::clamp(*value, 0.0f, 1.0f));
    }
    const bool active = ImGui::IsItemActive() || finger;
    ImGui::PopID();
    return {changed, active};
}

}  // namespace

bool knob(const char* id, ImVec2 size, float* value, const char* label, const char* text, KnobStyle style, bool compact, bool scale)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float labelH = Theme::px(16.0f);
    const float textH = compact ? 0.0f : Theme::px(16.0f);
    const float bodyH = size.y - labelH - textH;
    const float margin = Theme::px(scale ? 8.0f : 2.0f);   // room for the scale round it
    const float radius = std::max(4.0f, std::min(size.x, bodyH) * 0.5f - margin);
    // compact: just under the name, its scale clear of it; otherwise in the middle of its room
    const ImVec2 centre(pos.x + size.x * 0.5f,
                        compact ? pos.y + labelH + radius + margin : pos.y + labelH + bodyH * 0.5f);

    const Turn turned = turn(id, size, radius, value);
    const bool active = turned.active, changed = turned.changed;

    // Everything but the pointer comes from a cached body; only the pointer and the touch ring
    // are drawn fresh.
    cachedBody(draw, centre, radius, style, scale);
    const float capR = radius * 0.80f;
    const float a = sweepStart + sweep * std::clamp(*value, 0.0f, 1.0f);
    const float ca = std::cos(a), sa = std::sin(a);
    if (active) draw->AddCircle(centre, radius + Theme::px(2.0f), Theme::accent(0.9f), 0, Theme::px(2.0f));
    if (style == KnobStyle::evolver) {   // a white line, as the Evolver's
        draw->AddLine(ImVec2(centre.x + ca * capR * 0.30f, centre.y + sa * capR * 0.30f),
                      ImVec2(centre.x + ca * capR * 0.95f, centre.y + sa * capR * 0.95f), IM_COL32(240, 240, 240, 255), Theme::px(2.2f));
    } else if (style == KnobStyle::black) {   // a red line to read it by
        draw->AddLine(ImVec2(centre.x + ca * capR * 0.45f, centre.y + sa * capR * 0.45f),
                      ImVec2(centre.x + ca * radius * 0.98f, centre.y + sa * radius * 0.98f), IM_COL32(222, 46, 34, 255), Theme::px(3.0f));
    } else if (style == KnobStyle::silver) {
        draw->AddLine(ImVec2(centre.x + ca * capR * 0.25f, centre.y + sa * capR * 0.25f),
                      ImVec2(centre.x + ca * capR * 0.95f, centre.y + sa * capR * 0.95f), grey(0.08f), Theme::px(2.5f));
    } else {   // a console cap's white line (dark on the white cap)
        const ImU32 line = style == KnobStyle::white ? grey(0.08f) : IM_COL32(250, 250, 250, 255);
        draw->AddLine(ImVec2(centre.x + ca * capR * 0.2f, centre.y + sa * capR * 0.2f),
                      ImVec2(centre.x + ca * capR * 0.95f, centre.y + sa * capR * 0.95f), line, Theme::px(2.5f));
    }
    caption(draw, pos, size, labelH, textH, label, text, active, compact);
    return changed;
}

bool bandKnob(const char* id, ImVec2 centre, float radius, float* value, ImU32 band, ImU32 mark, ImU32 cap)
{
    const float reach = radius * bandReach;
    ImGui::SetCursorScreenPos(ImVec2(centre.x - reach, centre.y - reach));
    const Turn turned = turn(id, ImVec2(reach * 2.0f, reach * 2.0f), radius, value);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    cachedBody(draw, centre, radius, KnobStyle::banded, band != 0, band);
    if (cap) {
        litDisc(draw, centre, radius * 0.82f, Theme::mix(cap, IM_COL32_WHITE, 0.25f), cap);
        mark = IM_COL32(255, 255, 255, 255);
    }
    const float a = sweepStart + sweep * std::clamp(*value, 0.0f, 1.0f), ca = std::cos(a), sa = std::sin(a);
    if (turned.active) draw->AddCircle(centre, radius * 1.03f, Theme::accent(1.0f), 0, Theme::px(2.0f));
    draw->AddLine(ImVec2(centre.x + ca * radius * 0.32f, centre.y + sa * radius * 0.32f),
                  ImVec2(centre.x + ca * radius * 0.94f, centre.y + sa * radius * 0.94f), mark, std::max(Theme::px(2.0f), radius * 0.13f));
    return turned.changed;
}

}  // namespace widgets
