#include "PifPanel.hpp"

#include "NOTES/NoteRecorder.hpp"
#include "NOTES/RecordStrip.hpp"
#include "NOTES/KeyArp.hpp"

#include "AUDIO/Engine.hpp"
#include "ACID/LAIKA/Laika.hpp"
#include "MIDI/LiveKeys.hpp"
#include "CORE/Parameters.hpp"
#include "Pif.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "UI/View.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

/// @file PifPanel.cpp
/// @brief The PIF and the Laika drawn, and the step sequencer under them (PifPanel.hpp).

namespace {
ImU32 rgb(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
constexpr float pi = 3.14159265f;
const ImU32 ink = IM_COL32(24, 22, 24, 255);
const ImU32 white = IM_COL32(244, 243, 238, 255);
const ImU32 red = IM_COL32(214, 30, 52, 255);

/// The case under the metal: the PIF's graphite, the Laika's maroon (both were sold).
ImU32 caseColour(bool laika) { return laika ? rgb(58, 38, 46) : rgb(62, 66, 64); }

/// @brief The brushed top: the PIF's silver, the Laika's champagne.
void metal(ImDrawList* dl, ImVec2 a, ImVec2 b, bool laika)
{
    const ImU32 light = laika ? rgb(206, 196, 168) : rgb(200, 203, 206), dark = laika ? rgb(176, 163, 132) : rgb(172, 174, 178);
    dl->AddRectFilledMultiColor(a, b, light, light, dark, dark);
    dl->AddLine(ImVec2(a.x, a.y + 1), ImVec2(b.x, a.y + 1), rgb(255, 255, 255, 110), 1.5f);
}

/// @brief A drag up or down: the mouse's, a finger's or the wheel's.
float dragged(float unit)
{
    float dy = 0.0f;
    if (ImGui::IsItemActive()) dy = ImGui::GetIO().MouseDelta.y;
    else if (const widgets::touch::Finger* f = widgets::touch::drag()) dy = f->delta.y;
    if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) dy = -ImGui::GetIO().MouseWheel * unit;
    return dy;
}
}  // namespace

ImFont* PifPanel::cyrillic()
{
    constexpr ImWchar letter = 0x041F;
    if (ImGui::GetFont()->IsGlyphInFont(letter)) return ImGui::GetFont();
    for (ImFont* f : ImGui::GetIO().Fonts->Fonts)
        if (f->IsGlyphInFont(letter)) return f;
    return nullptr;
}

void PifPanel::fit(ImVec2 pos, ImVec2 size, float w, float h)
{
    scale = std::min(size.x / w, size.y / h);
    origin = ImVec2(pos.x + (size.x - w * scale) * 0.5f, pos.y + (size.y - h * scale) * 0.5f);
    dl = ImGui::GetWindowDrawList();
}

Parameter* PifPanel::p(int control) const { return params.find(voice.prefix + voice.key(control)); }

void PifPanel::text(float x, float y, const char* s, float size, bool centred, ImU32 colour, ImFont* font)
{
    if (!font) font = ImGui::GetFont();
    const ImVec2 ts = font->CalcTextSizeA(px(size), 1e9f, 0.0f, s);
    const ImVec2 c = at(x, y);
    dl->AddText(font, px(size), ImVec2(centred ? c.x - ts.x * 0.5f : c.x, c.y - ts.y * 0.5f), colour ? colour : ink, s);
}

void PifPanel::logo(float x, float y, const char* s, float size)
{
    // outlined letters: the ink all round, the metal inside
    ImFont* f = cyrillic();
    for (int k = 0; k < 16; ++k) {
        const float a = 2.0f * pi * static_cast<float>(k) / 16.0f;
        text(x + std::cos(a) * size * 0.045f, y + std::sin(a) * size * 0.045f, s, size, true, ink, f);
    }
    text(x, y, s, size, true, laika ? rgb(192, 180, 150) : rgb(188, 190, 194), f);
}

void PifPanel::grille(float x, float y, int columns, float gap)
{
    // the speaker's holes: staggered rows, each begun a little further in than the one under it
    static constexpr int begin[7] = {4, 3, 2, 1, 0, 1, 3}, shorter[7] = {3, 2, 1, 0, 0, 0, 1};
    for (int r = 0; r < 7; ++r)
        for (int c = begin[r]; c < columns - shorter[r]; ++c)
            dl->AddCircleFilled(at(x + (static_cast<float>(c) + (r % 2 ? 0.5f : 0.0f)) * gap, y + static_cast<float>(r) * gap * 0.8f), px(gap * 0.17f), ink, 12);
}

// --- the dogs, drawn round (0, 0) at their collar, about 2 units tall -----------------------------------
void PifPanel::piano(float x, float y, float s)
{
    const auto q = [&](float u, float v) { return at(x + u * s, y + v * s); };
    // its keyboard running back to the lettering, and the lid's edge
    const ImVec2 quad[4] = {q(0.12f, 1.02f), q(0.42f, 1.02f), q(1.12f, 0.16f), q(0.84f, 0.16f)};
    dl->AddConvexPolyFilled(quad, 4, white);
    dl->AddPolyline(quad, 4, ink, px(0.02f * s), ImDrawFlags_Closed);
    for (int k = 1; k < 14; ++k) {
        const float t = static_cast<float>(k) / 14.0f;
        dl->AddLine(q(0.12f + 0.72f * t, 1.02f - 0.86f * t), q(0.42f + 0.70f * t, 1.02f - 0.86f * t), ink, px((k % 3 ? 0.028f : 0.012f) * s));
    }
    dl->AddLine(q(0.84f, 0.16f), q(1.70f, 0.02f), ink, px(0.02f * s));
    dl->AddLine(q(1.70f, 0.02f), q(1.62f, 0.16f), ink, px(0.02f * s));
    dl->AddLine(q(0.42f, 1.02f), q(0.62f, 1.02f), ink, px(0.02f * s));
}

void PifPanel::pifDog(float x, float y, float s)
{
    const auto q = [&](float u, float v) { return at(x + u * s, y + v * s); };
    const auto r = [&](float u, float v) { return ImVec2(px(u * s), px(v * s)); };
    const float t = px(0.028f * s);
    // the tail coat
    const ImVec2 coat[] = {q(-0.22f, -0.02f), q(-0.52f, 0.14f), q(-0.78f, 0.62f), q(-0.92f, 0.92f), q(-0.42f, 0.86f), q(-0.3f, 1.0f), q(0.06f, 1.0f), q(0.2f, 0.5f), q(0.5f, 0.34f), q(0.46f, 0.2f), q(0.2f, 0.1f)};
    dl->AddConcavePolyFilled(coat, 11, ink);
    const ImVec2 shirt[] = {q(-0.16f, 0.02f), q(0.14f, 0.04f), q(0.1f, 0.5f), q(-0.06f, 0.62f), q(-0.14f, 0.4f)};
    dl->AddConvexPolyFilled(shirt, 5, white);
    // the hand waving, the hand on the keys
    for (const float a : {-1.95f, -1.45f, -0.95f, -0.3f}) {
        dl->AddLine(q(0.62f, 0.2f), q(0.62f + 0.24f * std::cos(a), 0.2f + 0.24f * std::sin(a)), ink, px(0.17f * s));
        dl->AddCircleFilled(q(0.62f + 0.24f * std::cos(a), 0.2f + 0.24f * std::sin(a)), px(0.085f * s), ink, 12);
    }
    dl->AddCircleFilled(q(0.62f, 0.22f), px(0.17f * s), ink, 20);
    for (const float a : {-1.95f, -1.45f, -0.95f, -0.3f}) {
        dl->AddLine(q(0.62f, 0.2f), q(0.62f + 0.24f * std::cos(a), 0.2f + 0.24f * std::sin(a)), white, px(0.115f * s));
        dl->AddCircleFilled(q(0.62f + 0.24f * std::cos(a), 0.2f + 0.24f * std::sin(a)), px(0.058f * s), white, 12);
    }
    dl->AddCircleFilled(q(0.62f, 0.22f), px(0.14f * s), white, 20);
    for (const float u : {-0.3f, -0.18f, -0.06f}) {
        dl->AddEllipseFilled(q(u, 0.98f), r(0.08f, 0.14f), white, 0.3f, 16);
        dl->AddEllipse(q(u, 0.98f), r(0.08f, 0.14f), ink, 0.3f, 16, t);
    }
    dl->AddEllipseFilled(q(0.0f, -0.08f), r(0.15f, 0.24f), ink, 0.0f, 20);   // the collar up to his chin
    // the head: the ears, the tuft, the long muzzle turned up, the bow tie
    for (const ImVec2 h : {ImVec2(-0.2f, -1.16f), ImVec2(-0.08f, -1.2f), ImVec2(0.04f, -1.14f)}) dl->AddLine(q(-0.08f, -0.92f), q(h.x, h.y), ink, px(0.06f * s));
    dl->AddEllipseFilled(q(-0.02f, -0.62f), r(0.34f, 0.36f), ink, 0.0f, 28);
    dl->AddEllipseFilled(q(0.08f, -0.56f), r(0.28f, 0.34f), white, 0.2f, 28);
    dl->AddEllipseFilled(q(0.3f, -0.48f), r(0.24f, 0.17f), white, -0.35f, 24);
    dl->AddEllipse(q(0.3f, -0.48f), r(0.24f, 0.17f), ink, -0.35f, 24, t);
    dl->AddEllipseFilled(q(0.16f, -0.42f), r(0.2f, 0.18f), white, 0.0f, 24);
    dl->AddEllipseFilled(q(-0.34f, -0.36f), r(0.17f, 0.36f), ink, 0.32f, 24);   // the ear hanging
    for (const float u : {0.04f, 0.2f}) {
        dl->AddEllipseFilled(q(u, -0.72f), r(0.07f, 0.12f), white, 0.0f, 16);
        dl->AddEllipse(q(u, -0.72f), r(0.07f, 0.12f), ink, 0.0f, 16, t);
        dl->AddEllipseFilled(q(u + 0.025f, -0.69f), r(0.034f, 0.06f), ink, 0.0f, 12);
    }
    dl->AddEllipseFilled(q(0.48f, -0.58f), r(0.12f, 0.09f), ink, -0.2f, 20);
    dl->AddBezierCubic(q(0.48f, -0.38f), q(0.4f, -0.2f), q(0.14f, -0.18f), q(0.06f, -0.34f), ink, t);
    dl->AddEllipseFilled(q(0.3f, -0.22f), r(0.06f, 0.1f), red, 0.2f, 14);
    dl->AddEllipse(q(0.3f, -0.22f), r(0.06f, 0.1f), ink, 0.2f, 14, t * 0.7f);
    dl->AddTriangleFilled(q(0.0f, 0.06f), q(-0.2f, -0.06f), q(-0.2f, 0.18f), ink);
    dl->AddTriangleFilled(q(0.0f, 0.06f), q(0.2f, -0.06f), q(0.2f, 0.18f), ink);
    dl->AddCircleFilled(q(0.0f, 0.06f), px(0.05f * s), white, 10);
    piano(x, y, s);
}

void PifPanel::laikaDog(float x, float y, float s)
{
    const auto q = [&](float u, float v) { return at(x + u * s, y + v * s); };
    const auto r = [&](float u, float v) { return ImVec2(px(u * s), px(v * s)); };
    const float t = px(0.028f * s);
    const ImU32 suit = rgb(228, 120, 52), tan = rgb(150, 96, 58);
    // the space suit, its sleeve up and the paw waving
    const ImVec2 body[] = {q(-0.3f, 0.0f), q(-0.6f, 0.22f), q(-0.74f, 0.66f), q(-0.7f, 1.0f), q(0.1f, 1.0f), q(0.2f, 0.56f), q(0.56f, 0.4f), q(0.5f, 0.2f), q(0.3f, 0.0f)};
    dl->AddConcavePolyFilled(body, 9, suit);
    dl->AddPolyline(body, 9, ink, t, ImDrawFlags_Closed);
    dl->AddLine(q(0.46f, 0.18f), q(0.54f, 0.42f), white, px(0.07f * s));   // the cuff
    for (const float a : {-1.9f, -1.35f, -0.8f}) {
        const float u = 0.68f + 0.17f * std::cos(a), v = 0.2f + 0.17f * std::sin(a);
        dl->AddCircleFilled(q(u, v), px(0.085f * s), ink, 14);
        dl->AddCircleFilled(q(u, v), px(0.06f * s), white, 14);
    }
    dl->AddCircleFilled(q(0.66f, 0.26f), px(0.16f * s), ink, 20);
    dl->AddCircleFilled(q(0.66f, 0.26f), px(0.135f * s), white, 20);
    dl->AddEllipseFilled(q(-0.12f, 0.96f), r(0.2f, 0.11f), white, 0.1f, 18);   // the paw on the keys
    dl->AddEllipse(q(-0.12f, 0.96f), r(0.2f, 0.11f), ink, 0.1f, 18, t);
    text(x - 0.22f * s, y + 0.4f * s, "СССР", 0.22f * s, true, white, cyrillic());

    // inside the helmet: her ears up with the tips folded, the dark mask, the white blaze
    dl->AddCircleFilled(q(0.06f, -0.56f), px(0.74f * s), rgb(190, 222, 240, 120), 48);
    for (const float side : {-1.0f, 1.0f}) {
        const float m = 0.04f;
        const ImVec2 ear[] = {q(m + side * 0.1f, -0.82f), q(m + side * 0.2f, -1.14f), q(m + side * 0.32f, -1.12f), q(m + side * 0.37f, -0.66f)};
        dl->AddConvexPolyFilled(ear, 4, tan);
        dl->AddPolyline(ear, 4, ink, t, ImDrawFlags_Closed);
        const ImVec2 fold[] = {q(m + side * 0.2f, -1.14f), q(m + side * 0.32f, -1.12f), q(m + side * 0.42f, -0.92f)};
        dl->AddConvexPolyFilled(fold, 3, rgb(96, 58, 36));
        dl->AddPolyline(fold, 3, ink, t, ImDrawFlags_Closed);
    }
    dl->AddEllipseFilled(q(0.04f, -0.56f), r(0.36f, 0.38f), tan, 0.0f, 32);
    dl->AddEllipse(q(0.04f, -0.56f), r(0.36f, 0.38f), ink, 0.0f, 32, t);
    const ImVec2 blaze[] = {q(0.0f, -0.92f), q(0.1f, -0.92f), q(0.16f, -0.5f), q(-0.04f, -0.5f)};
    dl->AddConvexPolyFilled(blaze, 4, white);
    dl->AddEllipseFilled(q(0.08f, -0.38f), r(0.21f, 0.2f), white, 0.0f, 24);
    dl->AddEllipse(q(0.08f, -0.38f), r(0.21f, 0.2f), ink, 0.0f, 24, t * 0.7f);
    for (const float u : {-0.1f, 0.2f}) {
        dl->AddEllipseFilled(q(u, -0.64f), r(0.062f, 0.085f), white, 0.0f, 16);
        dl->AddEllipseFilled(q(u + 0.012f, -0.63f), r(0.042f, 0.065f), ink, 0.0f, 14);
        dl->AddCircleFilled(q(u + 0.028f, -0.66f), px(0.016f * s), white, 8);
    }
    dl->AddEllipseFilled(q(0.09f, -0.47f), r(0.085f, 0.06f), ink, 0.0f, 18);
    dl->AddLine(q(0.09f, -0.42f), q(0.09f, -0.34f), ink, t);
    dl->AddBezierCubic(q(-0.05f, -0.35f), q(0.0f, -0.27f), q(0.07f, -0.28f), q(0.09f, -0.34f), ink, t);
    dl->AddBezierCubic(q(0.09f, -0.34f), q(0.11f, -0.28f), q(0.18f, -0.27f), q(0.23f, -0.35f), ink, t);
    dl->AddEllipseFilled(q(0.09f, -0.25f), r(0.045f, 0.075f), red, 0.0f, 12);
    // the helmet: the glass over her, its gleam, the collar, the aerial
    dl->AddCircle(q(0.06f, -0.56f), px(0.74f * s), ink, 56, px(0.05f * s));
    dl->AddCircle(q(0.06f, -0.56f), px(0.69f * s), rgb(255, 255, 255, 150), 56, px(0.02f * s));
    dl->PathArcTo(q(0.06f, -0.56f), px(0.58f * s), pi * 1.08f, pi * 1.36f, 16);
    dl->PathStroke(rgb(255, 255, 255, 230), px(0.07f * s));
    const ImVec2 collar[] = {q(-0.42f, -0.06f), q(0.52f, -0.06f), q(0.46f, 0.1f), q(-0.36f, 0.1f)};
    dl->AddConvexPolyFilled(collar, 4, white);
    dl->AddPolyline(collar, 4, ink, t, ImDrawFlags_Closed);
    for (const float u : {-0.26f, -0.06f, 0.16f, 0.36f}) dl->AddCircleFilled(q(u, 0.02f), px(0.028f * s), ink, 10);
    dl->AddLine(q(-0.5f, -1.02f), q(-0.68f, -1.3f), ink, t);
    dl->AddCircleFilled(q(-0.68f, -1.3f), px(0.05f * s), red, 12);
    piano(x, y, s);
}

// --- the controls --------------------------------------------------------------------------------------
void PifPanel::knob(int control, float x, float y, float r, const char* label)
{
    // the PIF's: black, with a bright metal cap
    Parameter* q = p(control);
    if (!q) return;
    float t = std::clamp(q->value(), 0.0f, 1.0f);
    ImGui::SetCursorScreenPos(at(x - r - 10, y - r - 10));
    ImGui::PushID(control + 300);
    ImGui::InvisibleButton("knob", ImVec2(px(2 * r + 20), px(2 * r + 20)));
    const float dy = dragged(px(4.0f));
    if (dy != 0.0f) { t = std::clamp(t - dy / px(240.0f), 0.0f, 1.0f); q->set(t); }
    ImGui::PopID();
    const ImVec2 c = at(x, y);
    dl->AddCircleFilled(ImVec2(c.x + px(3), c.y + px(5)), px(r), rgb(0, 0, 0, 120), 40);
    dl->AddCircleFilled(c, px(r), rgb(14, 14, 15), 40);
    dl->AddCircleFilled(c, px(r * 0.6f), rgb(196, 198, 202), 36);
    dl->AddCircle(c, px(r * 0.44f), rgb(228, 230, 232), 32, px(r * 0.06f));
    const float a = (-225.0f + 270.0f * t) * pi / 180.0f;
    dl->AddLine(ImVec2(c.x + std::cos(a) * px(r * 0.62f), c.y + std::sin(a) * px(r * 0.62f)), ImVec2(c.x + std::cos(a) * px(r * 0.96f), c.y + std::sin(a) * px(r * 0.96f)), white, px(r * 0.12f));
    if (label) text(x, y + r + 16, label, 18, true, rgb(206, 204, 200));
}

void PifPanel::smallKnob(int control, float x, float y, float r) { knob(control, x, y, r, nullptr); }

void PifPanel::slider(int control, float x, float y, float w, float h, const char* label, ImU32 stripe)
{
    Parameter* q = p(control);
    if (!q) return;
    ImGui::SetCursorScreenPos(at(x - w * 0.5f, y));
    ImGui::PushID(control + 600);
    ImGui::InvisibleButton("slider", ImVec2(px(w), px(h)));
    const float capH = 34.0f, capW = 46.0f, top = y + capH * 0.5f, bottom = y + h - capH * 0.5f;
    float t = std::clamp(q->value(), 0.0f, 1.0f);
    const widgets::touch::Finger* f = widgets::touch::drag();
    if (ImGui::IsItemActive() || f) {   // to where the finger is
        const float my = ImGui::IsItemActive() ? ImGui::GetIO().MousePos.y : f->pos.y;
        t = std::clamp((at(0, bottom).y - my) / std::max(1.0f, px(bottom - top)), 0.0f, 1.0f);
        if (t != q->value()) q->set(t);
    } else if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) {
        t = std::clamp(t + ImGui::GetIO().MouseWheel * 0.02f, 0.0f, 1.0f);
        q->set(t);
    }
    ImGui::PopID();
    for (int k = 0; k <= 4; ++k) {
        const float ty = top + (bottom - top) * static_cast<float>(k) / 4.0f;
        dl->AddLine(at(x - 22, ty), at(x + 22, ty), rgb(24, 22, 24, 110), px(1.5f));
    }
    dl->AddRectFilled(at(x - 4, top - 6), at(x + 4, bottom + 6), ink, px(4));
    const float cy = bottom - t * (bottom - top);
    dl->AddRectFilled(at(x - capW * 0.5f + 2, cy - capH * 0.5f + 4), at(x + capW * 0.5f + 2, cy + capH * 0.5f + 4), rgb(0, 0, 0, 90), px(5));
    dl->AddRectFilled(at(x - capW * 0.5f, cy - capH * 0.5f), at(x + capW * 0.5f, cy + capH * 0.5f), white, px(5));
    dl->AddRectFilled(at(x - capW * 0.5f, cy - 4), at(x + capW * 0.5f, cy + 4), stripe);
    dl->AddRect(at(x - capW * 0.5f, cy - capH * 0.5f), at(x + capW * 0.5f, cy + capH * 0.5f), rgb(120, 116, 108), px(5), px(1.5f));
    text(x, y + h + 14, label, 17);
}

void PifPanel::toggle(int control, float x, float y, float w, float h)
{
    Parameter* q = p(control);
    if (!q) return;
    const int n = std::max(2, voice.positions(control)), v = std::clamp(q->intValue(), 0, n - 1);
    ImGui::PushID(control + 700);
    if (pad("t", voice.positionName(control, v), x - w * 0.5f, y, w, h, false, 15)) q->set(static_cast<float>((v + 1) % n));
    // which of its positions, along the bottom
    for (int k = 0; k < n; ++k) {
        const float dx = x + (static_cast<float>(k) - 0.5f * static_cast<float>(n - 1)) * 12.0f;
        dl->AddCircleFilled(at(dx, y + h - 5), px(2.6f), k == v ? red : rgb(160, 156, 150), 8);
    }
    ImGui::PopID();
}

bool PifPanel::sideKey(const char* id, float x, float y, float w, float h, bool on, ImU32 colour)
{
    ImGui::SetCursorScreenPos(at(x - 10, y));
    const bool tapped = widgets::touch::button(id, ImVec2(px(w + 20), px(h)));
    // a key in its slot: pushed in, it goes over to the right
    dl->AddRectFilled(at(x - 4, y - 3), at(x + w + 4, y + h + 3), rgb(30, 30, 32), px(6));
    const float in = on ? 12.0f : 0.0f;
    dl->AddRectFilled(at(x + in, y + 2), at(x + w - 12 + in, y + h - 2), colour, px(5));
    dl->AddRectFilled(at(x + in + 3, y + 4), at(x + w - 15 + in, y + h * 0.35f), rgb(255, 255, 255, 60), px(4));
    return tapped;
}

bool PifPanel::pad(const char* id, const char* label, float x, float y, float w, float h, bool lit, float size)
{
    ImGui::SetCursorScreenPos(at(x, y));
    const bool pressed = widgets::touch::button(id, ImVec2(px(w), px(h)));
    const bool down = widgets::touch::hold().held;
    dl->AddRectFilled(at(x, y), at(x + w, y + h), lit ? red : down ? rgb(206, 204, 198) : white, px(4));
    dl->AddRect(at(x, y), at(x + w, y + h), rgb(90, 86, 82), px(4), px(1.5f));
    text(x + w * 0.5f, y + h * 0.5f, label, size, true, lit ? white : ink);
    return pressed;
}

void PifPanel::padColumn(int control, float x, float y, float w, float h, float gap)
{
    Parameter* q = p(control);
    if (!q) return;
    const int n = std::max(1, voice.positions(control)), v = q->intValue();
    ImGui::PushID(control + 500);
    for (int k = 0; k < n; ++k) {
        ImGui::PushID(k);
        if (pad("pad", voice.positionName(control, k), x, y + static_cast<float>(k) * (h + gap), w, h, v == k)) q->set(static_cast<float>(k));
        ImGui::PopID();
    }
    ImGui::PopID();
}

void PifPanel::power(float x, float y, float w, float h)
{
    Parameter* q = params.find(voice.prefix + "on");
    const bool on = q && q->boolValue();
    if (sideKey("power", x, y, w, h, on, on ? red : rgb(150, 36, 48)) && q) q->set(on ? 0.0f : 1.0f);
}

void PifPanel::keyboard(float x, float y, float w, float h)
{
    View::LiveTarget me;
    me.kind = View::LiveTarget::instrument;
    me.target = Seq1601::synthTarget(laika ? synths::laika : synths::pif, index);
    widgets::Keyboard& kb = laika ? laikaKeys : pifKeys;
    KeyArp& arp = KeyArp::of(me.target);
    widgets::arpKeyboard("keys", at(x, y), ImVec2(px(w), px(h)), kb, live::playing(me) ? live::heldNotes() : std::bitset<128>(), arp);
    int& was = heldKey[laika ? 1 : 0];
    const auto play = [&](int note, bool down) {
        if (laika) down ? engine.laika(index).noteOn(note, 100) : engine.laika(index).noteOff(note);
        else down ? engine.pif(index).noteOn(note, 100) : engine.pif(index).noteOff(note);
    };
    if (arp.takes()) {   // the arp plays the keys
        if (was >= 0) play(was, false);
        was = -1;
        return;
    }
    if (kb.pointer == was) return;
    if (kb.pointer >= 0) play(kb.pointer, true);   // the new key first: a slide keeps the gate
    if (was >= 0) play(was, false);
    was = kb.pointer;
}

// --- the faces -----------------------------------------------------------------------------------------
void PifPanel::pifFace(bool keysShown)
{
    // 1600 x 940; without the keys, 1600 x 740: the knobs side by side under the metal
    const float bottom = keysShown ? 940.0f : 740.0f;
    ImFont* cyr = cyrillic();
    const auto word = [&](const char* russian, const char* latin) { return cyr ? russian : latin; };
    dl->AddRectFilled(at(0, 0), at(1600, bottom), caseColour(false), px(22));
    dl->AddRectFilled(at(8, 8), at(26, bottom - 8), rgb(84, 88, 86), px(8));
    dl->AddRectFilled(at(1574, 8), at(1592, bottom - 8), rgb(84, 88, 86), px(8));
    metal(dl, at(34, 14), at(1566, 600), false);

    // the five keys down the left: power and vibrato, then the registers
    const float kx = 90, kw = 66;
    power(kx, 62, kw, 66);
    const auto key = [&](const char* id, int control, float y, float h, ImU32 colour = white) {
        Parameter* q = p(control);
        const bool on = q && q->boolValue();
        if (sideKey(id, kx, y, kw, h, on, colour) && q) q->set(on ? 0.0f : 1.0f);
    };
    key("vib", Pif::vibrato, 138, 66);
    key("noise", Pif::noise, 214, 66, rgb(196, 190, 172));   // not the original's: its hum and hiss, let through
    key("low", Pif::regLow, 318, 64);
    key("mid", Pif::regMid, 390, 64);
    key("high", Pif::regHigh, 462, 64);
    text(186, 95, word("ВКЛ.", "ON"), 26, false, 0, cyr);
    text(186, 171, word("ВИБР.", "VIBR."), 26, false, 0, cyr);
    text(186, 247, word("ШУМ", "NOISE"), 26, false, 0, cyr);
    text(186, 350, word("М–1", "M-1"), 26, false, 0, cyr);
    text(186, 422, "1–2", 26, false);
    text(186, 494, "2–3", 26, false);

    pifDog(540, 296, 205);
    grille(800, 112, 17, 43);
    logo(1130, 440, word("пиф", "pif"), 290);
    {   // the treble clef through the last letter
        const float cx = cyr ? 1272.0f : 1255.0f;
        dl->AddBezierCubic(at(cx - 8, 340), at(cx - 60, 250), at(cx + 30, 160), at(cx + 34, 236), ink, px(8));
        dl->AddBezierCubic(at(cx + 34, 236), at(cx + 34, 290), at(cx + 6, 300), at(cx + 8, 340), ink, px(8));
    }
    if (keysShown) {
        knob(Pif::volume, 128, 690, 46, nullptr);
        knob(Pif::tone, 128, 832, 46, nullptr);
        text(128, 758, "VOLUME", 17, true, rgb(206, 204, 200));
        text(128, 900, "TONE", 17, true, rgb(206, 204, 200));
        keyboard(240, 612, 1326, 314);
    } else {
        knob(Pif::volume, 128, 664, 40, "VOLUME");
        knob(Pif::tone, 300, 664, 40, "TONE");
        if (engine.pif(index).gateShown()) dl->AddCircleFilled(at(1530, 664), px(12), red, 20);
    }
}

void PifPanel::laikaFace(bool keysShown)
{
    // 2000 x 1000; without the keys, 2000 x 800
    using L = Laika;
    const float bottom = keysShown ? 1000.0f : 800.0f;
    ImFont* cyr = cyrillic();
    const auto word = [&](const char* russian, const char* latin) { return cyr ? russian : latin; };
    dl->AddRectFilled(at(0, 0), at(2000, bottom), caseColour(true), px(22));
    metal(dl, at(24, 12), at(1976, 786), true);

    // the header: the keys down its left, Laika, her name, the speaker
    power(70, 34, 60, 48);
    text(150, 58, word("ВКЛ.", "ON"), 24, false, 0, cyr);
    Parameter* both = p(L::duo);
    const bool duoOn = both && both->boolValue();
    if (sideKey("duo", 70, 92, 60, 48, duoOn, white) && both) both->set(duoOn ? 0.0f : 1.0f);
    text(150, 116, "DUO", 24, false);
    Parameter* hum = p(L::noise);
    const bool humOn = hum && hum->boolValue();
    if (sideKey("noise", 70, 150, 60, 48, humOn, rgb(196, 190, 172)) && hum) hum->set(humOn ? 0.0f : 1.0f);
    text(150, 174, word("ШУМ", "NOISE"), 24, false, 0, cyr);
    laikaDog(370, 138, 88);
    logo(820, 118, word("лайка", "laika"), 170);
    {   // a sputnik over it, its orbit round the name
        dl->AddEllipse(at(820, 122), ImVec2(px(300), px(62)), rgb(24, 22, 24, 170), -0.12f, 64, px(3));
        const ImVec2 b(1096, 58);
        for (const float dy : {-26.0f, -9.0f, 9.0f, 26.0f}) dl->AddLine(at(b.x, b.y), at(b.x + 66, b.y + dy - 12), ink, px(2.5f));
        dl->AddCircleFilled(at(b.x, b.y), px(17), ink, 24);
        dl->AddCircleFilled(at(b.x - 1, b.y - 1), px(14), rgb(216, 218, 222), 24);
        dl->AddCircleFilled(at(b.x - 5, b.y - 5), px(4), white, 12);
    }
    grille(1210, 36, 15, 32);
    if (keysShown) {
        knob(L::volume, 108, 846, 36, nullptr);
        knob(L::glide, 108, 938, 36, nullptr);
        text(108, 797, "VOLUME", 15, true, rgb(206, 204, 200));
        text(108, 988, "PORTAMENTO", 14, true, rgb(206, 204, 200));
        keyboard(210, 800, 1766, 190);
    } else {
        knob(L::volume, 1796, 96, 44, nullptr);
        knob(L::glide, 1910, 96, 44, nullptr);
        text(1796, 158, "VOLUME", 15);
        text(1910, 158, "PORTA", 15);
    }
    // TRANSPOSE: the keys two octaves down, as they are, or two up
    toggle(L::octave, 1145, 92, 96, 40);
    text(1145, 150, "TRANSPOSE", 13);
    const bool lit = engine.laika(index).gateShown();
    dl->AddCircleFilled(at(1130, 182), px(8), lit ? red : rgb(96, 62, 62), 16);
    const float l = engine.laika(index).lfoShown();
    dl->AddCircleFilled(at(1160, 182), px(8), rgb(static_cast<int>(90 + 140 * l), static_cast<int>(70 + 80 * l), 40), 16);

    // the sections, two rows of sliders, what each is fed under it
    const ImU32 blue = rgb(46, 96, 176), teal = rgb(30, 130, 112), orange = rgb(226, 120, 40), yellow = rgb(222, 178, 30), grey = rgb(110, 108, 104);
    struct Column { int control; const char* label; ImU32 stripe; int under = -1, under2 = -1; };
    struct Section { const char* name; const char* russian; std::vector<Column> columns; };
    const Section first[] = {
        {"VCO 1", "ГУН 1", {{L::v1Coarse, "COARSE", blue, L::v1Kbd}, {L::v1Fine, "FINE", blue}, {L::v1Fm1, "FM", orange, L::v1Fm1Src}, {L::v1Fm2, "FM", orange, L::v1Fm2Src}, {L::v1Pw, "WIDTH", blue}, {L::v1Pwm, "PWM", orange, L::v1PwmSrc}}},
        {"VCO 2", "ГУН 2", {{L::v2Coarse, "COARSE", teal, L::v2Sync}, {L::v2Fine, "FINE", teal}, {L::v2Fm1, "FM", orange, L::v2Fm1Src}, {L::v2Fm2, "FM", orange, L::v2Fm2Src}, {L::v2Pw, "WIDTH", teal}, {L::v2Pwm, "PWM", orange, L::v2PwmSrc}}},
        {"LFO", "ГНЧ", {{L::lfoFreq, "FREQ", orange}}},
        {"S/H MIXER", "ВЫБОРКА", {{L::shA, "INPUT 1", yellow, L::shASrc}, {L::shB, "INPUT 2", yellow, L::shBSrc}, {L::shLag, "LAG", yellow, L::shTrig}}},
    };
    const Section second[] = {
        {"MIXER", "СМЕСИТЕЛЬ", {{L::mixNoise, "NS / RING", grey, L::mixNoiseSrc, L::colour}, {L::mix1, "VCO 1", blue, L::mix1Src}, {L::mix2, "VCO 2", teal, L::mix2Src}}},
        {"VCF", "ФНЧ", {{L::vcfFreq, "FREQ", ink}, {L::vcfRes, "RES", ink}, {L::vcfKbd, "KYBD", grey, L::vcfKbdSrc}, {L::vcfMod, "MOD", orange, L::vcfModSrc}, {L::vcfEnv, "ENV", red, L::vcfEnvSrc}}},
        {"HPF", "ФВЧ", {{L::hpfFreq, "FREQ", ink}}},
        {"VCA", "УСИЛИТЕЛЬ", {{L::vcaGain, "GAIN", grey}, {L::vcaEnv, "ENV", red, L::vcaSrc}}},
        {"AR", "АР", {{L::arA, "ATTACK", red, L::arTrig}, {L::arR, "RELEASE", red}}},
        {"ADSR", "АДСР", {{L::adsrA, "ATTACK", red, L::adsrTrig}, {L::adsrD, "DECAY", red}, {L::adsrS, "SUSTAIN", red}, {L::adsrR, "RELEASE", red}}},
    };
    const auto row = [&](const Section* s, int count, float y) {
        int columns = 0;
        for (int k = 0; k < count; ++k) columns += static_cast<int>(s[k].columns.size());
        const float gap = 12.0f, colW = (1936.0f - gap * static_cast<float>(count - 1)) / static_cast<float>(columns);
        float x = 32.0f;
        for (int k = 0; k < count; ++k) {
            const float w = colW * static_cast<float>(s[k].columns.size());
            dl->AddRect(at(x, y), at(x + w, y + 278), rgb(24, 22, 24, 170), px(10), px(2));
            dl->AddRectFilled(at(x, y), at(x + w, y + 30), ink, px(10), ImDrawFlags_RoundCornersTop);
            const std::string title = cyr && s[k].columns.size() > 1 ? std::string(s[k].name) + "  " + s[k].russian : std::string(s[k].name);
            text(x + w * 0.5f, y + 15, title.c_str(), 18, true, white, cyr);
            for (std::size_t c = 0; c < s[k].columns.size(); ++c) {
                const Column& col = s[k].columns[c];
                const float cx = x + colW * (static_cast<float>(c) + 0.5f);
                slider(col.control, cx, y + 38, colW - 8, 142, col.label, col.stripe);
                if (col.under >= 0) toggle(col.under, cx, y + 210, colW - 14, col.under2 >= 0 ? 30 : 46);
                if (col.under2 >= 0) toggle(col.under2, cx, y + 244, colW - 14, 30);
            }
            x += w + gap;
        }
    };
    row(first, 4, 208);
    row(second, 6, 498);
}

// --- the step sequencer, as the Wasp's ------------------------------------------------------------------
template <class S> void PifPanel::drawSequencer(SynthCell<S>& synth, ImVec2 pos, ImVec2 size)
{
    fit(pos, size, seqWidth, seqHeight);
    ImGui::PushID("seq");
    double (&jumps)[16] = jumpShown[laika ? 1 : 0];
    const auto sw = [&](int c) { Parameter* q = p(c); return q ? q->intValue() : 0; };

    // the case and its metal, as the instrument over it
    dl->AddRectFilled(at(0, 0), at(seqWidth, seqHeight), caseColour(laika), px(18));
    metal(dl, at(20, 10), at(1980, seqHeight - 10), laika);

    const int page = std::clamp(sw(S::sqPage), 0, StepSeq::pages - 1);
    const int length = std::clamp(sw(S::sqLength) + 1, 1, StepSeq::steps);
    const int now = synth.sqStepShown();
    const bool running = sw(S::sqRun) == 1;

    // the page shown, at the left
    {
        char letter[2] = {static_cast<char>('A' + page), 0};
        text(91, 92, letter, 70);
        text(91, 150, "PAGE", 18);
        text(91, 190, S::positionName(S::sqDest + page, sw(S::sqDest + page)), 12);
        Parameter* amt = p(S::sqAmount + page);
        char a[16];
        std::snprintf(a, sizeof a, "%+.0f%%", static_cast<double>((amt ? amt->value() : 1.0f) * 2.0f - 1.0f) * 100.0);
        text(91, 214, a, 15);
    }
    dl->AddLine(at(150, 20), at(150, 290), ink, px(2.0f));

    // the steps: a light, a knob, SKIP / OFF / ON and STOP / CONT / JUMP
    const float x0 = 150.0f, stepW = (1968.0f - x0) / static_cast<float>(StepSeq::steps);
    const double t = ImGui::GetTime();
    for (int st = 0; st < StepSeq::steps; ++st) {
        const float cx = x0 + stepW * (static_cast<float>(st) + 0.5f);
        ImGui::PushID(st);
        const bool lit = st == now;
        if (lit) dl->AddCircleFilled(at(cx, 38), px(12), rgb(220, 30, 40, 70), 16);
        dl->AddCircleFilled(at(cx, 38), px(6), lit ? red : rgb(90, 60, 60), 16);
        smallKnob(S::sqKnob(page, st), cx, 96, 24);
        char n[4];
        std::snprintf(n, sizeof n, "%d", st + 1);
        text(cx, 150, n, 18);
        // the gate's three pads, then the flow's: JUMP springs back, going there
        Parameter* g = p(S::sqGate(st));
        Parameter* f = p(S::sqFlow(st));
        static constexpr const char* gateNames[3] = {"SKIP", "OFF", "ON"};
        static constexpr const char* flowNames[3] = {"STOP", "CONT", "JUMP"};
        const float pw = stepW * 0.5f - 6.0f, ph = 30.0f;
        for (int k = 0; k < 3; ++k) {
            const float y = 172.0f + static_cast<float>(k) * (ph + 4.0f);
            ImGui::PushID(k);
            if (g && pad("g", gateNames[k], cx - pw - 2, y, pw, ph, g->intValue() == k, 13)) g->set(static_cast<float>(k));
            const bool jumping = k == 2 && t < jumps[st];
            if (f && pad("f", flowNames[k], cx + 2, y, pw, ph, jumping || (k < 2 && f->intValue() == k) || (k == 2 && f->intValue() == 2), 13)) {
                if (k < 2) f->set(static_cast<float>(k));
                else {
                    synth.sqJump(st);
                    jumps[st] = t + 0.18;
                    if (f->intValue() == 2) f->set(1.0f);
                }
            }
            ImGui::PopID();
        }
        if (st == rec::Recorder::get().cursor(laika ? "laika" : "pif")) widgets::recordCursor(at(cx - stepW * 0.5f + 2, 24), at(cx + stepW * 0.5f - 2, 284));
        if (st >= length)   // past the LENGTH: dimmed, not played
            dl->AddRectFilled(at(cx - stepW * 0.5f + 2, 24), at(cx + stepW * 0.5f - 2, 284), rgb(0, 0, 0, 160), px(6));
        ImGui::PopID();
    }
    dl->AddLine(at(32, 290), at(1968, 290), ink, px(2.0f));

    // the sections under the steps, titled as the panel's are
    struct Section { float x0, x1; const char* name; };
    static constexpr Section sections[5] = {
        {32, 610, "PAGES"}, {610, 930, "CLOCK"}, {930, 1290, "PITCH"}, {1290, 1620, "PLAY"}, {1620, 1968, "RUN"},
    };
    for (const Section& sc : sections) {
        text((sc.x0 + sc.x1) * 0.5f, 312, sc.name, 22);
        if (sc.x1 < 1968) dl->AddLine(at(sc.x1, 290), at(sc.x1, seqHeight - 20), ink, px(2.0f));
    }
    dl->AddLine(at(32, 334), at(1968, 334), ink, px(2.0f));

    // PAGES: each page's pad (shows it), where it goes, how much
    for (int pg = 0; pg < StepSeq::pages; ++pg) {
        const float y = 348.0f + 50.0f * static_cast<float>(pg);
        ImGui::PushID(pg);
        char letter[2] = {static_cast<char>('A' + pg), 0};
        if (pad("page", letter, 46, y, 60, 42, pg == page, 22))
            if (Parameter* q = p(S::sqPage)) q->set(static_cast<float>(pg));
        if (Parameter* q = p(S::sqDest + pg)) {
            int d = q->intValue();
            dl->AddRectFilled(at(118, y), at(400, y + 42), rgb(236, 234, 228), px(6));
            ImGui::SetCursorScreenPos(at(118, y));
            char title[32];
            std::snprintf(title, sizeof title, "PAGE %c  ->  TO", 'A' + pg);
            if (widgets::choice("dest", title, d, S::sqDestCount(), [pg](int i) { return std::string(S::positionName(S::sqDest + pg, i)); },
                                ImVec2(px(282), px(42))))
                q->set(static_cast<float>(d));
        }
        if (Parameter* q = p(S::sqAmount + pg)) {
            float v = q->value() * 2.0f - 1.0f;
            dl->AddRectFilled(at(412, y), at(598, y + 42), rgb(236, 234, 228), px(6));
            ImGui::SetCursorScreenPos(at(416, y + 4));
            if (widgets::bipolarSlider("amount", ImVec2(px(178), px(34)), &v)) q->set((v + 1.0f) * 0.5f);
        }
        ImGui::PopID();
    }

    // CLOCK: its rate or note value, FREE or on the TEMPO, the gates' width
    {
        Parameter* c = p(S::sqClock);
        const float k = c ? c->value() : 0.5f;
        char label[24];
        if (sw(S::sqSync) == 1) std::snprintf(label, sizeof label, "%s", StepSeq::divisionName(k));
        else std::snprintf(label, sizeof label, "%.1f Hz", static_cast<double>(StepSeq::hz(k)));
        smallKnob(S::sqClock, 680, 404, 30);
        text(680, 470, label, 18);
        padColumn(S::sqSync, 736, 360, 84, 34, 6);   // FREE over TEMPO
        smallKnob(S::sqWidth, 868, 404, 30);
        text(868, 470, "WIDTH", 18);
    }

    // PITCH: what a page on PITCH plays
    padColumn(S::sqTranspose, 946, 346, 104, 32, 4);
    padColumn(S::sqRange, 1060, 346, 104, 32, 4);
    padColumn(S::sqQuant, 1174, 346, 104, 32, 4);
    text(998, 472, "TRANSPOSE", 15);
    text(1112, 472, "RANGE", 15);
    text(1226, 472, "QUANTIZE", 15);

    // PLAY: the order and how many steps
    if (Parameter* q = p(S::sqDir)) {
        int d = q->intValue();
        dl->AddRectFilled(at(1306, 348), at(1604, 390), rgb(236, 234, 228), px(6));
        ImGui::SetCursorScreenPos(at(1306, 348));
        if (widgets::choice("dir", "DIRECTION", d, 4, [](int i) { return std::string("DIR  ") + StepSeq::positionName(StepSeq::dir, i); },
                            ImVec2(px(298), px(42))))
            q->set(static_cast<float>(d));
    }
    if (Parameter* q = p(S::sqLength)) {
        int l = q->intValue();
        dl->AddRectFilled(at(1306, 400), at(1604, 442), rgb(236, 234, 228), px(6));
        ImGui::SetCursorScreenPos(at(1306, 400));
        if (widgets::choice("len", "LENGTH", l, StepSeq::steps, [](int i) { return "LENGTH  " + std::to_string(i + 1); }, ImVec2(px(298), px(42))))
            q->set(static_cast<float>(l));
    }
    {
        char line[48];
        if (synth.sqHaltedShown() && now >= 0) std::snprintf(line, sizeof line, "STOPPED AT STEP %d", now + 1);
        else if (now >= 0) std::snprintf(line, sizeof line, "STEP %d / %d", now + 1, length);
        else std::snprintf(line, sizeof line, "STEP -- / %d", length);
        text(1455, 472, line, 17);
    }

    // RUN: START, RESET, STEP, and the power (the top is not shown with the sequencer)
    if (pad("run", running ? "STOP" : "START", 1636, 346, 100, 56, running, 20))
        if (Parameter* q = p(S::sqRun)) q->set(running ? 0.0f : 1.0f);
    if (pad("reset", "RESET", 1746, 346, 100, 56, false, 20)) synth.sqReset();
    if (pad("step", "STEP", 1856, 346, 100, 56, false, 20)) synth.sqAdvance();
    Parameter* powered = params.find(voice.prefix + "on");
    const bool on = powered && powered->boolValue();
    if (pad("power", on ? "POWER ON" : "POWER OFF", 1636, 418, 150, 56, on, 18)) if (powered) powered->set(on ? 0.0f : 1.0f);
    {
        bool one = false, two = false;
        for (int pg = 0; pg < StepSeq::pages; ++pg) {
            one = one || S::sqDestControl(sw(S::sqDest + pg)) == -2;
            two = two || S::sqDestControl(sw(S::sqDest + pg)) == -3;
        }
        text(1876, 432, sw(S::sqSync) == 1 ? "ON THE TRANSPORT" : "FREE RUNNING", 13);
        text(1876, 456, one && two ? "PLAYS BOTH VOICES" : one ? "PLAYS THE VOICE" : two ? "PLAYS VCO 2" : "MODULATION ONLY", 13);
        const bool g = synth.gateShown();
        dl->AddCircleFilled(at(1958, 490), px(6), g ? red : rgb(90, 60, 60), 12);
    }
    ImGui::PopID();
}

void PifPanel::draw(ImVec2 pos, ImVec2 size, bool isLaika, bool seq)
{
    laika = isLaika;
    if (laika) voice = {synths::owner(synths::laika, index) + ".", [](int c) { return Laika::spec(c).key; }, [](int c) { return Laika::spec(c).positions; }, [](int c, int k) { return Laika::positionName(c, k); }};
    else voice = {synths::owner(synths::pif, index) + ".", [](int c) { return Pif::spec(c).key; }, [](int c) { return Pif::spec(c).positions; }, [](int c, int k) { return Pif::positionName(c, k); }};
    const float w = laika ? 2000.0f : 1600.0f;
    ImGui::PushID(laika ? "laika" : "pif");
    if (!seq) {
        fit(pos, size, w, laika ? 1000.0f : 940.0f);
        laika ? laikaFace(true) : pifFace(true);
    } else {
        // the face over the sequencer, which has the width the page allows
        const float faceH = laika ? 800.0f : 740.0f, gap = 8.0f;
        const float seqH = std::min(size.x * seqHeight / seqWidth, size.y * (laika ? 0.42f : 0.46f));
        fit(pos, ImVec2(size.x, size.y - seqH - gap), w, faceH);
        laika ? laikaFace(false) : pifFace(false);
        const ImVec2 under(pos.x, pos.y + size.y - seqH), room(size.x, seqH);
        laika ? drawSequencer(engine.laika(index), under, room) : drawSequencer(engine.pif(index), under, room);
    }
    ImGui::PopID();
}
